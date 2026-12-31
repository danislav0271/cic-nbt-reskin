/*
 * sys/socket.h for the CIC toolchain (written for this project).
 *
 * openqnx does not ship the QNX socket library headers. QNX 6.3's TCP/IP stack and libsocket.so.2
 * are NetBSD-derived, so the values below are the BSD 4.4 / NetBSD ones (sockaddr with sa_len).
 * Every function is exported by the car's libsocket.so.2 (toolchain/mkstub.py --list).
 * Not proven on the CIC yet: AF_UNIX and SOCK_DGRAM are the only values our code uses
 * (socketpair for the CFW adapter/renderer link); a wrong value makes socketpair fail, nothing else.
 */
#ifndef _SYS_SOCKET_H_INCLUDED
#define _SYS_SOCKET_H_INCLUDED

#include <sys/types.h>
#include <sys/uio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int socklen_t;
typedef unsigned char sa_family_t;

struct sockaddr {
	unsigned char sa_len;
	sa_family_t sa_family;
	char sa_data[14];
};

struct msghdr {
	void *msg_name;
	socklen_t msg_namelen;
	struct iovec *msg_iov;
	int msg_iovlen;
	void *msg_control;
	socklen_t msg_controllen;
	int msg_flags;
};

#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define SOCK_RAW       3
#define SOCK_SEQPACKET 5

#define AF_UNSPEC 0
#define AF_LOCAL  1
#define AF_UNIX   AF_LOCAL
#define AF_INET   2
#define PF_UNSPEC AF_UNSPEC
#define PF_LOCAL  AF_LOCAL
#define PF_UNIX   AF_UNIX
#define PF_INET   AF_INET

#define SOL_SOCKET   0xffff
#define SO_REUSEADDR 0x0004
#define SO_KEEPALIVE 0x0008
#define SO_BROADCAST 0x0020
#define SO_SNDBUF    0x1001
#define SO_RCVBUF    0x1002
#define SO_SNDTIMEO  0x1005
#define SO_RCVTIMEO  0x1006
#define SO_ERROR     0x1007
#define SO_TYPE      0x1008

#define MSG_OOB       0x0001
#define MSG_PEEK      0x0002
#define MSG_DONTROUTE 0x0004
#define MSG_EOR       0x0008
#define MSG_TRUNC     0x0010
#define MSG_CTRUNC    0x0020
#define MSG_WAITALL   0x0040
#define MSG_DONTWAIT  0x0080

#define SHUT_RD   0
#define SHUT_WR   1
#define SHUT_RDWR 2

int socket(int, int, int);
int socketpair(int, int, int, int *);
int bind(int, const struct sockaddr *, socklen_t);
int connect(int, const struct sockaddr *, socklen_t);
int listen(int, int);
int accept(int, struct sockaddr *, socklen_t *);
ssize_t send(int, const void *, size_t, int);
ssize_t recv(int, void *, size_t, int);
ssize_t sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
ssize_t sendmsg(int, const struct msghdr *, int);
ssize_t recvmsg(int, struct msghdr *, int);
int setsockopt(int, int, int, const void *, socklen_t);
int getsockopt(int, int, int, void *, socklen_t *);
int shutdown(int, int);
int getsockname(int, struct sockaddr *, socklen_t *);
int getpeername(int, struct sockaddr *, socklen_t *);

#ifdef __cplusplus
}
#endif

#endif /* _SYS_SOCKET_H_INCLUDED */
