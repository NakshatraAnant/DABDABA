# Linux dedicated server of the game, for Edgegap (Mumbai).
# Build context: Build/LinuxServer/LinuxServer, the output of Scripts/build_server_linux.bat. deploy.sh assembles it:
#   docker build -f Server/edgegap/Dockerfile --build-context scripts=Server/edgegap Build/LinuxServer/LinuxServer
FROM ubuntu:22.04

RUN apt-get update \
	&& apt-get install -y --no-install-recommends ca-certificates curl tini \
	&& rm -rf /var/lib/apt/lists/* \
	&& useradd --create-home --uid 10001 dabdaba

WORKDIR /server
COPY --chown=dabdaba:dabdaba . /server/
COPY --from=scripts --chown=dabdaba:dabdaba start_server.sh /server/start_server.sh
RUN chmod 0755 /server/start_server.sh \
	&& chmod 0755 /server/Dabdaba/Binaries/Linux/DabdabaServer* \
	&& mkdir -p /server/Dabdaba/Saved \
	&& chown -R dabdaba:dabdaba /server/Dabdaba/Saved

# Unreal refuses to run as root.
USER dabdaba
EXPOSE 7777/udp

# Secrets (DABDABA_NAKAMA_HTTP_KEY) come from the environment at run time and are never part of the image.
ENTRYPOINT ["/usr/bin/tini", "--", "/server/start_server.sh"]
