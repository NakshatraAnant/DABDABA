# Dedicated servers on Edgegap

One image runs both kinds of server. Nakama starts history sessions on demand; a city server runs all the time.

| File | Purpose |
| --- | --- |
| `Dockerfile` | Ubuntu image around the Linux server build, not running as root |
| `start_server.sh` | Checks the environment, chooses the first map, passes on shutdown, ends the deployment of a finished history session |
| `edgegap_app.json` | App and version settings; `${NAME}` is filled from the environment |
| `render_app.mjs` | Fills the template |
| `deploy.sh` | Build, push, register |

## Environment

For `deploy.sh`: `EDGEGAP_APP_NAME`, `EDGEGAP_APP_VERSION`, `EDGEGAP_IMAGE` (the project path in the registry, such as `my-org/dabdaba-server`), `EDGEGAP_API_TOKEN`, `EDGEGAP_REGISTRY_USERNAME`, `EDGEGAP_REGISTRY_TOKEN`. Optional: `EDGEGAP_REGISTRY`, `EDGEGAP_API_URL`, `EDGEGAP_MAX_DURATION` (minutes, 90), `DABDABA_MAX_PLAYERS`, `DABDABA_SERVER_BUILD`.

For the server: `DABDABA_NAKAMA_URL`, `DABDABA_NAKAMA_HTTP_KEY`, `DABDABA_SERVER_ID`. `deploy.sh` stores them in the app version, the key as a secret. Keep all of them out of the repository.

## Steps

1. `Scripts\build_server_linux.bat` (needs the Linux cross-compile toolchain). The result is `Build/LinuxServer/LinuxServer`.
2. In Git Bash: `Server/edgegap/deploy.sh`. It builds the image and prints what it would send. Nothing leaves the PC.
3. Try the image locally: `docker run --rm -p 7777:7777/udp -e DABDABA_NAKAMA_URL=... -e DABDABA_NAKAMA_HTTP_KEY=... -e DABDABA_SERVER_ID=mumbai-1 <image>`.
4. With the founder's approval: `Server/edgegap/deploy.sh --yes`.
5. Put the new `EDGEGAP_APP_VERSION` in Nakama's environment.

## City server

A history version stops after 90 minutes at most, which protects against forgotten sessions. A city must not stop, so register a separate version for it, with `EDGEGAP_MAX_DURATION=0` and for example `EDGEGAP_APP_VERSION=0.1.0-city`, and start it from the Edgegap dashboard in the Mumbai location. It is billed by the minute until it is stopped. For a permanent city compare the price of a reserved host in `docs/02_Technical_design.md`.

On shutdown the server gets 60 seconds to save every character.
