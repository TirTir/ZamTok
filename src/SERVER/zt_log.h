#ifndef _ZT_LOG_H_
#define _ZT_LOG_H_

/* flockfile keeps the timestamp and message together across threads. */
#define LOG_ERR(fmt, ...)  do { \
    flockfile(stdout); \
    ZT_LOG_TIMESTAMP(); \
    printf("[ERROR] (%s:%d) " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
    funlockfile(stdout); \
} while (0)

#define LOG_INFO(fmt, ...) do { \
    flockfile(stdout); \
    ZT_LOG_TIMESTAMP(); \
    printf("[INFO]  (%s:%d) " fmt, __FILE__, __LINE__, ##__VA_ARGS__); \
    funlockfile(stdout); \
} while (0)

#define LOG_MSG(fmt, ...) do { \
    flockfile(stdout); \
    ZT_LOG_TIMESTAMP(); \
    printf(fmt, ##__VA_ARGS__); \
    funlockfile(stdout); \
} while (0)

#endif
