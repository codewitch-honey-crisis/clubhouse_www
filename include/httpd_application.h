#ifndef HTTPD_APPLICATION_H
#define HTTPD_APPLICATION_H
// Included by the generated httpd_content.h (implementation section).
// Put anything your .clasp pages need here: globals, helpers, etc.
#include <Arduino.h>
extern char time_fmt[];
extern char free_fmt[];

void update_free_fmt();
void update_time_fmt();
static void httpd_send_block(const char* data, size_t len, void* arg);
static void httpd_send_expr(const char* expr, void* arg);
// not using these presently
#if 0
static void httpd_send_expr(int expr, void* arg);
static void httpd_send_expr(unsigned int expr, void* arg);
static void httpd_send_expr(long expr, void* arg);
static void httpd_send_expr(unsigned long expr, void* arg);
static void httpd_send_expr(float expr, void* arg);
static void httpd_send_expr(double expr, void* arg);
static void httpd_send_expr(bool expr, void* arg);
#endif

#endif // HTTPD_APPLICATION_H
