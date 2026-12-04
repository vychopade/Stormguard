# Build host for StormGuard's QNX cross-build: Ubuntu 22.04 x86_64, one of
# the host OSes QNX lists for SDP 8.0. The SDP itself is NOT in the image
# (it is licensed); mount an installed ~/qnx800 and ~/.qnx at run time:
#
#   docker build -t stormguard-qnx-host scripts/qnx
#   docker run --rm -it -v "$HOME/qnx800:/root/qnx800:ro" -v "$HOME/.qnx:/root/.qnx" \
#     -v "$PWD:/src" -w /src stormguard-qnx-host \
#     bash -lc 'source /root/qnx800/qnxsdp-env.sh && scripts/build_qnx.sh'
#
# QNX's CI guidance runs automated builds in a container or VM like this one
# but with a concurrent build-licence server; whether the free non-commercial
# licence allows that is not stated, so CI does not use this yet.
FROM ubuntu:22.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
      cmake make ca-certificates curl openssh-client python3 && \
    rm -rf /var/lib/apt/lists/*
