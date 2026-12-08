#ifndef ZT_FUNC_H
#define ZT_FUNC_H

#include "zt_common.h"

int socket_init(int *sock_out);
int socket_bind(int sock_fd, int port);
int socket_event_loop(int listen_fd);
int socket_set_nonblocking(int sock_fd);
int socket_send(int sock_fd, const char *buf, int len);

int ctx_init(zt_server_ctx_t *ctx);
int ctx_http_insert(zt_server_ctx_t *ctx, int client_fd, struct sockaddr_in client_addr);
int ctx_http_free(zt_server_ctx_t *ctx);

int http_join(int sock_fd, const char *buf, req_t *request);
int http_login(int sock_fd, const char *buf, req_t *request);
int http_create_room(int sock_fd, const char *buf, req_t *request);
int http_search_room(int sock_fd, const char *buf, req_t *request);
int http_join_room(int sock_fd, const char *buf, req_t *request);
int http_list_rooms(int sock_fd, const char *buf, req_t *request);
int http_list_friends(int sock_fd, const char *buf, req_t *request);
int http_invite_room(int sock_fd, const char *buf, req_t *request);
int http_send_message(int sock_fd, const char *buf, req_t *request);
int http_list_messages(int sock_fd, const char *buf, req_t *request);
int msg_respond(int sock_fd, req_t *request, int status, zt_err_code_t err_code,
		const char *data_json);
int http_find_user(int sock_fd, const char *buf, req_t *request);
int http_add_friend(int sock_fd, const char *buf, req_t *request);
int ws_handshake(int sock_fd, const char *buf, req_t *request);

int hdl_accept(int listen_fd, int epfd);
int hdl_socket(int epfd, int client_fd);
int hdl_header(char *header_buf, char *request_buf, int status, req_t *msg);
int hdl_header_mime(char *content_type, int size, const char *uri);
void hdl_bad_request(int client_fd);
int hdl_send_http_json(int client_fd, res_t *response);
int hdl_send_all(int client_fd, const char *buf, size_t len);
int hdl_send_error(int client_fd, int status, zt_err_code_t err_code);

int log_file_init(const char *dir, int keep_days);
void log_file_close(void);

#endif
