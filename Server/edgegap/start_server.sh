#!/usr/bin/env bash
# Starts the dedicated server inside the container: a city, or a history session when Nakama deployed one.
set -euo pipefail

fail() {
	echo "start_server: $*" >&2
	exit 64
}

PORT="${DABDABA_PORT:-7777}"
KIND="${DABDABA_SESSION_KIND:-city}"
MAX_PLAYERS="${DABDABA_MAX_PLAYERS:-100}"
ROOT="${DABDABA_SERVER_ROOT:-/server}"

[[ "$PORT" =~ ^[0-9]{2,5}$ ]] || fail "DABDABA_PORT must be a port number"
[[ "$MAX_PLAYERS" =~ ^[0-9]{1,3}$ ]] || fail "DABDABA_MAX_PLAYERS must be a number"
[[ -n "${DABDABA_NAKAMA_URL:-}" ]] || fail "DABDABA_NAKAMA_URL is not set"
[[ -n "${DABDABA_NAKAMA_HTTP_KEY:-}" ]] || fail "DABDABA_NAKAMA_HTTP_KEY is not set"

case "$KIND" in
	city)
		[[ -n "${DABDABA_SERVER_ID:-}" ]] || fail "DABDABA_SERVER_ID is not set (characters belong to one city)"
		MAP="${DABDABA_MAP:-/Game/Maps/Mumbai/Mumbai_WP}"
		;;
	history)
		MISSION="${DABDABA_HISTORY_MISSION_ID:-}"
		[[ "$MISSION" =~ ^[a-z0-9_]+$ ]] || fail "DABDABA_HISTORY_MISSION_ID is missing or malformed"
		# The game opens the mission level itself (UDabdabaHistorySessionLauncher); the small front-end map is only the first step.
		MAP="${DABDABA_MAP:-/Game/Maps/Frontend/Frontend}"
		;;
	*)
		fail "DABDABA_SESSION_KIND must be city or history"
		;;
esac
[[ "$MAP" =~ ^/Game/[A-Za-z0-9_/]+$ ]] || fail "DABDABA_MAP is not a map path"

BINARY=""
for CANDIDATE in "$ROOT"/Dabdaba/Binaries/Linux/DabdabaServer "$ROOT"/Dabdaba/Binaries/Linux/DabdabaServer-Linux-Shipping; do
	if [[ -x "$CANDIDATE" ]]; then
		BINARY="$CANDIDATE"
		break
	fi
done
[[ -n "$BINARY" ]] || fail "no server binary in $ROOT/Dabdaba/Binaries/Linux"

echo "start_server: $KIND on $MAP, port $PORT, up to $MAX_PLAYERS players"

# The key is read from the environment by the game, so it never appears in the process list.
CHILD=0
stop() {
	[[ "$CHILD" -gt 0 ]] && kill -TERM "$CHILD" 2>/dev/null || true
}
trap stop TERM INT
"$BINARY" Dabdaba "$MAP?MaxPlayers=$MAX_PLAYERS" -server -log -stdout -FullStdOutLogOutput -unattended -nosteam -port="$PORT" &
CHILD=$!
STATUS=0
wait "$CHILD" || STATUS=$?
if kill -0 "$CHILD" 2>/dev/null; then
	# The signal interrupted the first wait; the server is still saving characters.
	STATUS=0
	wait "$CHILD" || STATUS=$?
fi

# Edgegap bills until the deployment is deleted. It gives every container a self-stop address for this.
if [[ "$KIND" == "history" && -n "${ARBITRIUM_DELETE_URL:-}" && -n "${ARBITRIUM_DELETE_TOKEN:-}" ]]; then
	curl --silent --show-error --max-time 15 --request DELETE --header "authorization: ${ARBITRIUM_DELETE_TOKEN}" "$ARBITRIUM_DELETE_URL" >/dev/null || echo "start_server: self-stop failed; max_duration will end the deployment" >&2
fi
exit "$STATUS"
