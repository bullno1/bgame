#define _GNU_SOURCE
#include "internal.h"
#include <errno.h>
#include <poll.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static bgame_rc_handle_t
to_handle(int fd) {
	return (bgame_rc_handle_t)fd + 1;
}

static int
to_fd(bgame_rc_handle_t handle) {
	return (int)(handle - 1);
}

static bool
make_address(const char* endpoint, bool is_path, struct sockaddr_un* address, socklen_t* length) {
	size_t name_len = strlen(endpoint);
	size_t prefix_len = is_path ? 0 : 1;
	if (name_len == 0 || prefix_len + name_len >= sizeof(address->sun_path)) { return false; }

	memset(address, 0, sizeof(*address));
	address->sun_family = AF_UNIX;
	memcpy(address->sun_path + prefix_len, endpoint, name_len);
	*length = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + prefix_len + name_len);
	if (is_path) { *length += 1; }
	return true;
}

static bool
is_served(const struct sockaddr_un* address, socklen_t length) {
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (fd < 0) { return true; }

	bool served = connect(fd, (const struct sockaddr*)address, length) == 0;
	close(fd);
	return served;
}

bgame_rc_listen_result_t
bgame_rc_platform_listen(const char* endpoint, bool is_path, bgame_rc_handle_t* listener) {
	struct sockaddr_un address;
	socklen_t length;
	if (!make_address(endpoint, is_path, &address, &length)) { return BGAME_RC_LISTEN_FAILED; }

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (fd < 0) { return BGAME_RC_LISTEN_FAILED; }

	int bound = bind(fd, (const struct sockaddr*)&address, length);
	if (bound != 0 && errno == EADDRINUSE && is_path && !is_served(&address, length)) {
		unlink(address.sun_path);
		bound = bind(fd, (const struct sockaddr*)&address, length);
	}

	if (bound != 0) {
		bgame_rc_listen_result_t result = errno == EADDRINUSE
			? BGAME_RC_LISTEN_IN_USE
			: BGAME_RC_LISTEN_FAILED;
		close(fd);
		return result;
	}

	if (listen(fd, 4) != 0) {
		if (is_path) { unlink(address.sun_path); }
		close(fd);
		return BGAME_RC_LISTEN_FAILED;
	}

	*listener = to_handle(fd);
	return BGAME_RC_LISTEN_OK;
}

void
bgame_rc_platform_close_listener(bgame_rc_handle_t listener) {
	int fd = to_fd(listener);
	struct sockaddr_un address = { 0 };
	socklen_t length = sizeof(address);
	bool has_path = getsockname(fd, (struct sockaddr*)&address, &length) == 0
		&& length > offsetof(struct sockaddr_un, sun_path)
		&& address.sun_path[0] != '\0';
	if (has_path) { unlink(address.sun_path); }
	close(fd);
}

bool
bgame_rc_platform_accept(bgame_rc_handle_t listener, bgame_rc_handle_t* connection) {
	while (true) {
		int fd = accept4(to_fd(listener), NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
		if (fd < 0) {
			if (errno == EINTR || errno == ECONNABORTED) { continue; }
			return false;
		}

		struct ucred peer;
		socklen_t peer_len = sizeof(peer);
		bool same_user = getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &peer_len) == 0
			&& peer.uid == geteuid();
		if (!same_user) {
			close(fd);
			continue;
		}

		*connection = to_handle(fd);
		return true;
	}
}

bool
bgame_rc_platform_connect(const char* endpoint, bool is_path, bgame_rc_handle_t* connection) {
	struct sockaddr_un address;
	socklen_t length;
	if (!make_address(endpoint, is_path, &address, &length)) { return false; }

	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (fd < 0) { return false; }

	if (connect(fd, (const struct sockaddr*)&address, length) != 0) {
		close(fd);
		return false;
	}

	*connection = to_handle(fd);
	return true;
}

int
bgame_rc_platform_read(bgame_rc_handle_t connection, void* data, int size) {
	int fd = to_fd(connection);
	while (true) {
		ssize_t num_bytes = recv(fd, data, (size_t)size, 0);
		if (num_bytes > 0) { return (int)num_bytes; }

		if (num_bytes < 0) {
			if (errno == EINTR) { continue; }
			if (errno == EAGAIN || errno == EWOULDBLOCK) { return 0; }
			return BGAME_RC_IO_CLOSED;
		}

		struct pollfd state = { .fd = fd };
		poll(&state, 1, 0);
		return (state.revents & (POLLHUP | POLLERR)) != 0 ? BGAME_RC_IO_CLOSED : BGAME_RC_IO_EOF;
	}
}

int
bgame_rc_platform_write(bgame_rc_handle_t connection, const void* data, int size) {
	int fd = to_fd(connection);
	while (true) {
		ssize_t num_bytes = send(fd, data, (size_t)size, MSG_NOSIGNAL);
		if (num_bytes >= 0) { return (int)num_bytes; }

		if (errno == EINTR) { continue; }
		if (errno == EAGAIN || errno == EWOULDBLOCK) { return 0; }
		return BGAME_RC_IO_CLOSED;
	}
}

void
bgame_rc_platform_close(bgame_rc_handle_t connection) {
	close(to_fd(connection));
}
