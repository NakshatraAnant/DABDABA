#!/usr/bin/env bash
# Builds the server image, pushes it to the Edgegap registry and registers it as an app version.
#
#   Server/edgegap/deploy.sh            build locally and print what would be sent; nothing leaves this machine
#   Server/edgegap/deploy.sh --yes      also push and register (uploads; registry storage and later deployments can cost money)
#   Server/edgegap/deploy.sh --skip-build [--yes]
#
# It never starts a server. Nakama starts history sessions; the README describes the city server.
set -euo pipefail

YES=0
BUILD=1
for ARG in "$@"; do
	case "$ARG" in
		--yes) YES=1 ;;
		--skip-build) BUILD=0 ;;
		*) echo "unknown option: $ARG" >&2; exit 64 ;;
	esac
done

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
CONTEXT="${DABDABA_SERVER_BUILD:-$REPO/Build/LinuxServer/LinuxServer}"
API="${EDGEGAP_API_URL:-https://api.edgegap.com}"
API="${API%/}"
export EDGEGAP_REGISTRY="${EDGEGAP_REGISTRY:-registry.edgegap.com}"
export DABDABA_MAX_PLAYERS="${DABDABA_MAX_PLAYERS:-100}"
# Minutes after which Edgegap stops a deployment by itself. 90 suits history sessions; a city version needs 0 (no limit).
export EDGEGAP_MAX_DURATION="${EDGEGAP_MAX_DURATION:-90}"

need() {
	local MISSING=()
	for NAME in "$@"; do
		[[ -n "${!NAME:-}" ]] || MISSING+=("$NAME")
	done
	if [[ ${#MISSING[@]} -gt 0 ]]; then
		echo "Set these environment variables first: ${MISSING[*]}" >&2
		exit 65
	fi
}

need EDGEGAP_APP_NAME EDGEGAP_APP_VERSION EDGEGAP_IMAGE
[[ "$EDGEGAP_APP_VERSION" =~ ^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$ ]] || { echo "EDGEGAP_APP_VERSION must be a valid image tag" >&2; exit 65; }
[[ "$EDGEGAP_APP_NAME" =~ ^[A-Za-z0-9][A-Za-z0-9._-]{2,63}$ ]] || { echo "EDGEGAP_APP_NAME must be 3 to 64 letters, digits, dots or dashes" >&2; exit 65; }
IMAGE="$EDGEGAP_REGISTRY/$EDGEGAP_IMAGE:$EDGEGAP_APP_VERSION"

if [[ "$BUILD" -eq 1 ]]; then
	if [[ ! -d "$CONTEXT/Dabdaba/Binaries/Linux" ]]; then
		echo "No server build in $CONTEXT. Run Scripts/build_server_linux.bat first." >&2
		exit 66
	fi
	docker build --platform linux/amd64 --file "$HERE/Dockerfile" --build-context "scripts=$HERE" --tag "$IMAGE" "$CONTEXT"
fi

if [[ "$YES" -ne 1 ]]; then
	echo
	echo "DRY RUN. With --yes this script would:"
	echo "  1. docker login $EDGEGAP_REGISTRY   (as EDGEGAP_REGISTRY_USERNAME)"
	echo "  2. docker push $IMAGE"
	echo "  3. POST $API/v1/app   (only if the app does not exist)"
	echo "  4. POST $API/v1/app/$EDGEGAP_APP_NAME/version"
	if BODY="$(node "$HERE/render_app.mjs" version --redact 2>&1)"; then
		echo "$BODY"
	else
		echo "  (body not shown: $BODY)"
	fi
	echo "Registry storage and every later deployment can be billed to the Edgegap account."
	exit 0
fi

need EDGEGAP_API_TOKEN EDGEGAP_REGISTRY_USERNAME EDGEGAP_REGISTRY_TOKEN DABDABA_NAKAMA_URL DABDABA_NAKAMA_HTTP_KEY DABDABA_SERVER_ID

# Headers and bodies go through files readable only by this user, so no secret shows up in the process list.
umask 077
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
printf 'header = "authorization: %s"\nheader = "content-type: application/json"\n' "token ${EDGEGAP_API_TOKEN#token }" > "$WORK/curl.conf"

api() {
	local METHOD="$1" URL="$2" DATA="${3:-}"
	local ARGS=(--silent --show-error --max-time 60 --config "$WORK/curl.conf" --request "$METHOD" --output "$WORK/response.json" --write-out '%{http_code}')
	[[ -z "$DATA" ]] || ARGS+=(--data-binary "@$DATA")
	curl "${ARGS[@]}" "$API$URL"
}

node "$HERE/render_app.mjs" application > "$WORK/application.json"
node "$HERE/render_app.mjs" version > "$WORK/version.json"

printf '%s' "$EDGEGAP_REGISTRY_TOKEN" | docker login "$EDGEGAP_REGISTRY" --username "$EDGEGAP_REGISTRY_USERNAME" --password-stdin
docker push "$IMAGE"

CODE="$(api GET "/v1/app/$EDGEGAP_APP_NAME")"
if [[ "$CODE" == "404" ]]; then
	CODE="$(api POST "/v1/app" "$WORK/application.json")"
fi
[[ "$CODE" =~ ^2 ]] || { echo "Edgegap app check failed ($CODE): $(head -c 500 "$WORK/response.json")" >&2; exit 1; }

CODE="$(api POST "/v1/app/$EDGEGAP_APP_NAME/version" "$WORK/version.json")"
[[ "$CODE" =~ ^2 ]] || { echo "Creating the version failed ($CODE): $(head -c 500 "$WORK/response.json")" >&2; exit 1; }

echo "Registered $EDGEGAP_APP_NAME $EDGEGAP_APP_VERSION. Set EDGEGAP_APP_VERSION=$EDGEGAP_APP_VERSION in Nakama's environment to use it."
