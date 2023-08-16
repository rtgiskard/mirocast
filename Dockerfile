FROM debian:bullseye

CMD ["/bin/bash"]
WORKDIR /cc

RUN \
	sed -i 's/deb.debian.org/mirrors.ustc.edu.cn/g' /etc/apt/sources.list; \
	sed -i 's|security.debian.org/debian-security|mirrors.ustc.edu.cn/debian-security|g' /etc/apt/sources.list

RUN apt-get update && apt-get install -y --no-install-recommends \
	zstd tree ripgrep fd-find neovim iproute2 iputils-ping curl \
	gcc g++ golang valac make cmake meson patch fakeroot git git-lfs \
	gettext intltool valadoc help2man dpkg-dev dh-make dh-cargo debhelper

RUN apt-get update && apt-get install -y --no-install-recommends \
	libspdlog-dev

# vi: set filetype=dockerfile :
