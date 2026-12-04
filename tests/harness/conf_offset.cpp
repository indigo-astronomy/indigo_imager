// Prints where the saved solver choice is in the config file, how long the file is and where
// the saved scheduler switch is,
// so the tests do not hard code the conf_t layout.

#include <cstddef>
#include <cstdio>
#include <conf.h>

conf_t conf;

int main() {
	printf("%zu %zu %zu\n", offsetof(conf_t, solver_agent_type), sizeof(conf_t), offsetof(conf_t, scheduler_enabled));
	return 0;
}
