#ifndef ASTRA_ASSERT_H
#define ASTRA_ASSERT_H

void abort(void) __attribute__((noreturn));
#define assert(expression) ((expression) ? (void)0 : abort())

#endif
