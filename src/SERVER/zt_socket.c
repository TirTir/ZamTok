#include "zt_inc.h"

extern unsigned char g_client_fd[(MAX_CLIENTS + 7) / 8];

int socket_set_nonblocking(int socket )
{
	int flags = -1;
	int rc = 0;

	if( socket < 0 )
	{
		LOG_MSG("[SET_NONBLOCKING] Socket is Wrong\n");
		return ZT_RC_ARG_INVALID;
	}

	/* Get Original FD Status */
	flags = fcntl( socket, F_GETFL, 0 );
	if( flags < 0 )
	{
		LOG_MSG("[SET_NONBLOCKING] Fnctl Get Fail\n");
		return ZT_RC_SOCKET;
	}

	rc = fcntl( socket, F_SETFL, flags | O_NONBLOCK );
	if( rc < 0 )
	{
		LOG_MSG("[SET_NONBLOCKING] Fnctl Nonblock Set Fail\n");
		return ZT_RC_SOCKET;
	}

	return ZT_RC_OK;
}

int socket_bind( int socket, int port )
{
	int rc = 0;
	struct sockaddr_in sin;

	if( socket < 0 )
	{
		LOG_MSG("[SOCKET_Bind] Socket is Wrong\n");
		return ZT_RC_ARG_INVALID;
	}

	if( port < 0 )
	{
		LOG_MSG("[SOCKET_Bind] Port is Wrong\n");
		return ZT_RC_ARG_INVALID;
	}

	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_ANY);
	sin.sin_port = htons( port );

	rc = bind( socket, (struct sockaddr *)&sin, sizeof(sin));
	if( rc < 0 )
	{
		LOG_MSG("[SOCKET_Bind] Socket Bind Fail <%d:%s>\n", errno, strerror(errno));
 		return ZT_RC_SOCKET;
	}
	
	rc = listen( socket, MAX_CLIENTS );
	if( rc < 0 )
	{
		LOG_MSG("[SOCKET_Bind] Socket listen Fail <%d:%s>\n", errno, strerror(errno));
 		return ZT_RC_SOCKET;
	}

	return ZT_RC_OK;

}

int socket_init( int *pSocket )
{
	int rc = 0;
	int fd = -1, opt = 1;
	
	if( pSocket == NULL )
	{
		LOG_MSG("[SOCKET_Init] Socket is NULL\n");
	}

	/* 
	*) create socket
	*) domain / type / protocol 
	*/
	fd = socket( AF_INET, SOCK_STREAM, 0 );
	if( fd < 0 )
	{
		LOG_MSG("[SOCKET_Init] Socket Create Fail <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_SOCKET;
	}

	rc = setsockopt( fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(int) );
	if( rc < 0 )
	{
		LOG_MSG("[SOCKET_Init] Socket Set Opt Fail <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_SOCKET;
	}

	*pSocket = fd;
	
	return ZT_RC_OK;

}

int socket_accept( int socket, int epfd )
{
	struct sockaddr_in tClientAddr;
	socklen_t addrlen = sizeof(tClientAddr);
	struct epoll_event tEv;

	int nClientFD = -1;
	int rc = 0;

	if ( socket < 0 || epfd < 0 )
	{
		LOG_MSG("[SOCKET_Accept] Socket FD or Epoll FD is Wrong <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_ARG_INVALID;
	}

	while ( (nClientFD = accept( socket, (struct sockaddr *)&tClientAddr, &addrlen )) > 0 )
	{
		LOG_FMT_CENTER("Connecting");
		LOG_MSG("FD=%d from %s:%d\n", nClientFD, inet_ntoa(tClientAddr.sin_addr), ntohs(tClientAddr.sin_port));
		
        tEv.events = EPOLLIN | EPOLLET;
		tEv.data.fd = nClientFD;
		
		rc = epoll_ctl( epfd, EPOLL_CTL_ADD, nClientFD, &tEv );
	    if( rc < 0 )
	    	break;
    }

	if( rc < 0 || nClientFD < 0 || ( errno != EAGAIN && errno != EWOULDBLOCK ))
	{
		LOG_MSG("[SOCKET_Accept] Socket Accept Fail <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_SOCKET;
	}

	return ZT_RC_OK;
}

int socket_send( int socket, const char *buf, int len )
{
	int rc = 0;
	
	if( socket < 0 || buf == NULL || len <= 0 )
	{
		LOG_MSG("[SOCKET_Send] Socket FD or Buffer is Wrong\n");
		return ZT_RC_ARG_INVALID;
	}

	rc = write( socket, buf, len );
	if( rc < 0 )
	{
		LOG_ERR("[SOCKET_Send] Write Fail <%d:%s>\n", errno, strerror(errno));
		return ZT_RC_SOCKET;
	}
	
	LOG_MSG("===============Send Response===============\n");
	LOG_MSG("===============Send Response===============\n");
	LOG_MSG("%s\n", buf);
	LOG_MSG("===============Send Response===============\n");
	LOG_MSG("===============Send Response===============\n");

	return rc;
}

int socket_event_loop( int socket )
{
	struct epoll_event tEv, tEvents[MAX_EVENTS];

	int fd = -1, epfd;
	int i, n, rc = 0;

	/* create epoll instance */

	epfd = epoll_create1(0);
	if( epfd < 0 )
	{
		LOG_MSG("[EventLoop] Epoll Create Fail\n");
		return ZT_RC_SOCKET;
	}

	/* Listening socket: new connection events */

	tEv.events = EPOLLIN;
	tEv.data.fd = socket;
	
	rc = epoll_ctl( epfd, EPOLL_CTL_ADD, socket, &tEv );
	if( rc < 0 )
	{
		LOG_MSG("[EventLoop] Epoll Control Fail\n");
		goto close_event;
	}

	rc = socket_set_nonblocking( socket );
	if( rc < 0 )
	{
		LOG_MSG("[EventLoop] Set Nonblocking Fail\n");
		goto close_event;
	}

	LOG_FMT_CENTER("Waiting Connecting");

	while(1)
	{
		n = epoll_wait( epfd, tEvents, MAX_EVENTS, WS_PING_TICK_MS );
		if( n < 0 )
		{
			if( errno == EINTR )
				continue;
			else
			{
				LOG_MSG("[EventLoop] Epoll Wait Fail\n");
				goto close_event;
			}
        }

		ws_ping_tick();

		for( i = 0; i < n; i++ )
		{
			fd = tEvents[i].data.fd;
			
			if( fd == socket )
			{
				/* New Clients Connection */
				rc = hdl_accept( socket, epfd );
				if( rc < 0 )
				{
					LOG_MSG("[EventLoop] HDL_ACCEPT fail\n");
					goto close_event;
				}
			}
			else
			{
				if( tEvents[i].events & ( EPOLLRDHUP | EPOLLHUP | EPOLLERR ) )
				{
					LOG_MSG("[EventLoop] Client FD=%d connection closed (events=0x%x)\n",
						fd, tEvents[i].events);
					(void)epoll_ctl( epfd, EPOLL_CTL_DEL, fd, NULL );
					ws_conn_close( fd );
					close( fd );
					if ( fd >= 0 && fd < MAX_CLIENTS )
						g_client_fd[fd/8] &= (unsigned char)~( 1 << ( fd % 8 ) );
					continue;
				}

				if( tEvents[i].events & EPOLLIN )
				{
					rc = hdl_socket( epfd, fd );
					if( rc != ZT_RC_OK )
					{
						/* Client disconnect or bad request: close only this fd and keep serving */
						if( rc == ZT_RC_FAIL )
							LOG_MSG("[EventLoop] Client FD=%d disconnect, closing\n", fd);
						else
							LOG_MSG("[EventLoop] HDL_SOCKET fail FD=%d (rc=%d), closing\n", fd, rc);
						(void)epoll_ctl( epfd, EPOLL_CTL_DEL, fd, NULL );
						ws_conn_close( fd );
						close( fd );
						if ( fd >= 0 && fd < MAX_CLIENTS )
							g_client_fd[fd/8] &= (unsigned char)~( 1 << ( fd % 8 ) );
					}
				}
			}
		}
	}

	return ZT_RC_OK;

close_event:
	/* Reached only on fatal errors (listener/epoll setup failure, etc.) */
	if ( fd >= 0 )
		close(fd);
	return ZT_RC_SOCKET;
}
