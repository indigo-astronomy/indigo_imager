/* coverage build only: write the coverage data when the tests stop the application with SIGTERM */
#include <signal.h>
#include <unistd.h>
extern void __gcov_dump(void);
static void on_term(int sig) {
	(void)sig;
	__gcov_dump();
	_exit(0);
}
__attribute__((constructor)) static void install(void) {
	signal(SIGTERM, on_term);
}
