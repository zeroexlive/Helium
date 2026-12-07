FROM golang:1.27-alpine AS build
WORKDIR /src
COPY go.mod ./
COPY *.go ./
RUN CGO_ENABLED=0 GOOS=linux go build -trimpath -ldflags="-s -w" -o /helium-license .

FROM alpine:3.21
RUN addgroup -S helium && adduser -S helium -G helium \
    && mkdir -p /data && chown helium:helium /data
COPY --from=build /helium-license /usr/local/bin/helium-license
USER helium
ENV HELIUM_LICENSE_ADDR=:8090 \
    HELIUM_LICENSE_DATA_DIR=/data
EXPOSE 8090
VOLUME ["/data"]
HEALTHCHECK --interval=30s --timeout=3s --start-period=5s \
  CMD wget -q -O /dev/null http://127.0.0.1:8090/api/v1/health || exit 1
ENTRYPOINT ["/usr/local/bin/helium-license"]
