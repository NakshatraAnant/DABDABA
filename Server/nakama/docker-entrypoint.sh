#!/bin/sh
# Starts Nakama: creates or updates Nakama's own tables, then runs the server with every secret
# taken from the environment. The game's tables are created by InitModule (migrations/).
set -eu

need() {
	eval "v=\${$1:-}"
	if [ -z "$v" ]; then
		echo "missing required environment variable $1 (see .env.example)" >&2
		exit 1
	fi
}
for name in DATABASE_ADDRESS NAKAMA_HTTP_KEY NAKAMA_SERVER_KEY DABDABA_SESSION_ENCRYPTION_KEY \
	NAKAMA_REFRESH_ENCRYPTION_KEY NAKAMA_CONSOLE_USERNAME NAKAMA_CONSOLE_PASSWORD NAKAMA_CONSOLE_SIGNING_KEY; do
	need "$name"
done

/nakama/nakama migrate up --database.address "$DATABASE_ADDRESS"

set -- --config /nakama/data/local.yml \
	--name "${NAKAMA_NODE_NAME:-dabdaba-1}" \
	--database.address "$DATABASE_ADDRESS" \
	--socket.server_key "$NAKAMA_SERVER_KEY" \
	--runtime.http_key "$NAKAMA_HTTP_KEY" \
	--session.encryption_key "$DABDABA_SESSION_ENCRYPTION_KEY" \
	--session.refresh_encryption_key "$NAKAMA_REFRESH_ENCRYPTION_KEY" \
	--console.username "$NAKAMA_CONSOLE_USERNAME" \
	--console.password "$NAKAMA_CONSOLE_PASSWORD" \
	--console.signing_key "$NAKAMA_CONSOLE_SIGNING_KEY"

# Variables the module reads through ctx.env. Unset ones are not passed.
for name in DABDABA_SESSION_ENCRYPTION_KEY DABDABA_SEASON1_START DABDABA_HISTORY_LOCAL_SERVER \
	EDGEGAP_API_TOKEN EDGEGAP_API_URL EDGEGAP_APP_NAME EDGEGAP_APP_VERSION EDGEGAP_PORT_NAME EDGEGAP_STATUS_POLLS \
	GOOGLE_PLAY_PACKAGE_NAME GOOGLE_PLAY_SERVICE_ACCOUNT_JSON GOOGLE_IAP_CLIENT_EMAIL GOOGLE_IAP_PRIVATE_KEY \
	DABDABA_REWARDED_ADS DABDABA_ALLOW_UNREVIEWED_STORY DABDABA_STORY_DEBUG EOS_DEPLOYMENT_ID EOS_CLIENT_ID EOS_CLIENT_SECRET; do
	eval "v=\${$name:-}"
	if [ -n "$v" ]; then set -- "$@" --runtime.env "$name=$v"; fi
done

# Google Play keys for Nakama's own refund notifications (the module validates purchases itself).
if [ -n "${GOOGLE_IAP_CLIENT_EMAIL:-}" ] && [ -n "${GOOGLE_IAP_PRIVATE_KEY:-}" ]; then
	set -- "$@" --iap.google.client_email "$GOOGLE_IAP_CLIENT_EMAIL" \
		--iap.google.private_key "$(printf '%b' "$GOOGLE_IAP_PRIVATE_KEY")" \
		--iap.google.package_name "${GOOGLE_PLAY_PACKAGE_NAME:-}"
	if [ -n "${GOOGLE_IAP_NOTIFICATIONS_ID:-}" ]; then
		set -- "$@" --iap.google.notifications_endpoint_id "$GOOGLE_IAP_NOTIFICATIONS_ID"
	fi
fi

exec /nakama/nakama "$@"
