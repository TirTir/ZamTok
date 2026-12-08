#ifndef _ZT_EVT_H_
#define _ZT_EVT_H_

/* socket: connected socket fd. is_client: 1 = client (no accept), 0 = server (uses accept) */
int EventLoop(int socket, int is_client);

#endif
