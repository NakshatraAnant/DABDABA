# Nakama with the Dabdaba module baked in. Build: docker build -t dabdaba-nakama .
# src/generated/data.ts must be current first: node ../../Tools/DataBuild/build.mjs
ARG NAKAMA_VERSION=3.26.0

FROM node:22-slim AS module
WORKDIR /work
COPY package.json package-lock.json ./
RUN npm ci
COPY tsconfig.json ./
COPY scripts ./scripts
COPY migrations ./migrations
COPY src ./src
RUN npx tsc --noEmit -p tsconfig.json && npm run build && npm run check-bundle

FROM heroiclabs/nakama:${NAKAMA_VERSION}
COPY --from=module /work/build/index.js /nakama/data/modules/index.js
COPY local.yml /nakama/data/local.yml
COPY docker-entrypoint.sh /nakama/docker-entrypoint.sh
# A Windows checkout may carry CRLF, which /bin/sh cannot run.
RUN sed -i 's/\r$//' /nakama/docker-entrypoint.sh && chmod +x /nakama/docker-entrypoint.sh
EXPOSE 7349 7350 7351
ENTRYPOINT ["/bin/sh", "/nakama/docker-entrypoint.sh"]
HEALTHCHECK --interval=10s --timeout=5s --start-period=30s --retries=5 CMD ["/nakama/nakama", "healthcheck"]
