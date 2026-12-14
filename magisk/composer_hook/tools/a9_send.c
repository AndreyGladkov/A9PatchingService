#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s command...\n", argv[0]);
        return 2;
    }
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    const char name[] = "a9_eink_socket";
    memcpy(addr.sun_path + 1, name, sizeof name - 1);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    socklen_t len = (socklen_t)(sizeof addr.sun_family + 1 + sizeof name - 1);
    if (fd < 0 || connect(fd, (struct sockaddr *)&addr, len) < 0) {
        perror("connect");
        return 1;
    }
    for (int i = 1; i < argc; i++) {
        dprintf(fd, "%s\n", argv[i]);
        usleep(100000);
    }
    close(fd);
    return 0;
}
