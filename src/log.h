#ifndef LOG_H
#define LOG_H

int log_init(void);
void log_shutdown(void);
void log_info(const char *fmt, ...);
void log_error(const char *fmt, ...);

#endif
