#ifndef LOG_H
#define LOG_H
void log_open(const char *path, long cap_bytes);
void log_write(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#define LOGI(...) log_write('I', __VA_ARGS__)
#define LOGW(...) log_write('W', __VA_ARGS__)
#define LOGE(...) log_write('E', __VA_ARGS__)
#endif
