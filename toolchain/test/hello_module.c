/* hello_module: a shared object like our HmiMain module; one exported C function, no
 * constructors, uses libc only. */
#include <string.h>

int hello_module_answer(const char *s)
{
	return (int)strlen(s) + 40;
}
