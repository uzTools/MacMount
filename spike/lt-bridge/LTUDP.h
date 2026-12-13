/* LocalTalk over UDP for the X11 port: one LLAP packet per datagram.
   LT_PORT = our port, LT_PEER = peer port, both on 127.0.0.1. */
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
static int lt_fd = -1;
static struct sockaddr_in lt_peer;
static unsigned char lt_rx[2048];
GLOBALVAR ui3p LT_TxBuffer = NULL;
GLOBALVAR ui4r LT_TxBuffSz = 0;
GLOBALVAR ui3p LT_RxBuffer = NULL;
GLOBALVAR ui5r LT_RxBuffSz = 0;
static unsigned char lt_tx[LT_TxBfMxSz];
LOCALFUNC int InitLocalTalk(void)
{
	struct sockaddr_in a;
	const char *p = getenv("LT_PORT"), *q = getenv("LT_PEER");
	LT_TxBuffer = lt_tx;
	if (! p || ! q) return trueblnr;
	lt_fd = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	a.sin_port = htons(atoi(p));
	if (bind(lt_fd, (struct sockaddr *)&a, sizeof a)) { lt_fd = -1; return trueblnr; }
	fcntl(lt_fd, F_SETFL, O_NONBLOCK);
	lt_peer = a;
	lt_peer.sin_port = htons(atoi(q));
	return trueblnr;
}
GLOBALOSGLUPROC LT_TransmitPacket(void)
{
	if (lt_fd >= 0)
		sendto(lt_fd, lt_tx, LT_TxBuffSz, 0, (struct sockaddr *)&lt_peer, sizeof lt_peer);
}
GLOBALOSGLUPROC LT_ReceivePacket(void)
{
	ssize_t n;
	if (lt_fd < 0) return;
	n = recv(lt_fd, lt_rx, sizeof lt_rx, 0);
	if (n >= 3) { LT_RxBuffer = lt_rx; LT_RxBuffSz = n; }
}
