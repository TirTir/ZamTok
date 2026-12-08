#include <mysql/mysql.h>

MYSQL *conn;

#define HOST localhost
#define USER yjkim
#define PASSWORD 1234

int db_connect()
{
	int rc = -1;

	/* 1. Init conn */
	conn = mysql_init(NULL);
	if(conn == NULL)
	{
		LOG_ERR("[ZT_DB_CONNECT] mysql_init fail: %s\n", mysql_error(conn));
		return DB_ERROR;
	}

	/* 2. Connect to DB */
	rc = mysql_real_connect(conn, HOST, USER, PASSWORD, "database", 0, NULL, 0);
	if(rc == NULL)
	{
		LOG_ERR("[ZT_DB_CONNECT] mysql_real_connect fail: %s\n", mysql_error(conn));
		return DB_ERROR;
	}

	return ZT_RC_OK;
}

int db_query()
{
	
}
