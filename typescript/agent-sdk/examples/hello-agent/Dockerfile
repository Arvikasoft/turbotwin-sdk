# The example links the SDK packages with file: paths outside this directory,
# which a build context cannot reach. docker-compose.yml passes each one as a
# named build context; build them first so that each has its dist/.
FROM --platform=linux/amd64 node:22-slim AS builder
WORKDIR /app

COPY --from=spacetimedb package.json ./spacetimedb/
COPY --from=spacetimedb dist ./spacetimedb/dist
COPY --from=turbotwin-sdk package.json ./turbotwin-sdk/
COPY --from=turbotwin-sdk dist ./turbotwin-sdk/dist
COPY --from=agent-sdk package.json ./agent-sdk/
COPY --from=agent-sdk dist ./agent-sdk/dist
COPY package.json ./

# Point the file: links at the copies. The linked packages are installed as the
# built libraries they are: no devDependencies, no prepare build.
RUN npm pkg set dependencies.@turbotwin/agent-sdk=file:./agent-sdk dependencies.turbotwin-sdk=file:./turbotwin-sdk \
 && cd agent-sdk && npm pkg set dependencies.turbotwin-sdk=file:../turbotwin-sdk \
 && cd ../turbotwin-sdk && npm pkg set dependencies.spacetimedb=file:../spacetimedb \
 && for d in agent-sdk turbotwin-sdk spacetimedb; do (cd /app/$d && npm pkg delete devDependencies scripts.prepare); done
RUN npm install

COPY tsconfig.json vite.config.ts ./
COPY src ./src
RUN npm run build && npm prune --omit=dev

FROM --platform=linux/amd64 node:22-slim
WORKDIR /app

COPY --from=builder /app/package.json ./
COPY --from=builder /app/node_modules ./node_modules
COPY --from=builder /app/spacetimedb ./spacetimedb
COPY --from=builder /app/turbotwin-sdk ./turbotwin-sdk
COPY --from=builder /app/agent-sdk ./agent-sdk
COPY --from=builder /app/dist ./dist
COPY turbotwin-agent.json ./

ENV NODE_ENV=production
EXPOSE 3000

CMD ["node", "dist/index.js"]
