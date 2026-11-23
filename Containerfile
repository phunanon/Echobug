FROM ubuntu:22.04
RUN apt-get update && apt-get install -y --no-install-recommends make gcc libc6-dev gcc-avr binutils-avr avr-libc \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
