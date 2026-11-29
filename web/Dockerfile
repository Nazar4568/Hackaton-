# Build from the repo root: docker build -f web/Dockerfile .
# nginx serves the bundle and forwards /api to the backend, so the app calls its own origin.
# VITE_API_URL can still point the bundle at another backend (baked in at build time).
FROM node:22-alpine AS build
WORKDIR /repo/web
COPY web/package.json web/package-lock.json ./
RUN npm ci
COPY shared /repo/shared
COPY web ./
ARG VITE_API_URL=
ENV VITE_API_URL=$VITE_API_URL
RUN npm run build

FROM nginx:1.27-alpine
COPY --from=build /repo/web/dist /usr/share/nginx/html
COPY web/nginx.conf /etc/nginx/conf.d/default.conf
EXPOSE 80
