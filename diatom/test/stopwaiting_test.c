/* diatom_proto_stop_waiting (src/proto.c): the launcher's STOP or QUIT seen
 * among the lines waiting, with none of them taken, over a real socket. */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "diatom.h"

void diatom_port_log(diatom_log_level l, const char *m) { (void)l; (void)m; }

static int g_fails;

static void check(const char *name, bool ok)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", name);
	if (!ok) g_fails++;
}

static void say(int fd, const char *line) { if (write(fd, line, strlen(line)) < 0) g_fails++; }

int main(void)
{
	char path[64];
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	diatom_msg m;
	int fd = socket(AF_UNIX, SOCK_STREAM, 0), i;

	snprintf(path, sizeof path, "/tmp/dstop-%d.sock", (int)getpid());
	strcpy(a.sun_path, path);
	check("listens", diatom_proto_listen(path));
	check("no launcher, no stop", !diatom_proto_stop_waiting());
	check("connected", connect(fd, (struct sockaddr *)&a, sizeof a) == 0);
	for (i = 0; i < 50 && !diatom_proto_connected(); i++) diatom_proto_poll(&m, 20, true);

	check("nothing sent, no stop", !diatom_proto_stop_waiting());
	say(fd, "SETMUTE\ton=1\nPAUSE\n");
	check("other lines are no stop", !diatom_proto_stop_waiting());
	say(fd, "STOPPED\nST");
	check("nor a longer word or half a line", !diatom_proto_stop_waiting());
	say(fd, "OP\n");
	check("STOP behind them is seen", diatom_proto_stop_waiting());
	check("and seen again, still there", diatom_proto_stop_waiting());
	check("the first line is still the first", diatom_proto_poll(&m, 0, true) == DIATOM_MSG_SETMUTE);
	check("then the next", diatom_proto_poll(&m, 0, true) == DIATOM_MSG_PAUSE);
	diatom_proto_poll(&m, 0, true);         /* STOPPED, no verb of ours */
	check("then the STOP", diatom_proto_poll(&m, 0, true) == DIATOM_MSG_STOP);
	check("and no stop is left", !diatom_proto_stop_waiting());
	say(fd, "QUIT\n");
	check("QUIT is one too", diatom_proto_stop_waiting());
	diatom_proto_close();
	unlink(path);
	return g_fails ? 1 : 0;
}
