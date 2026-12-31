/* bad_module: has a constructor, which HmiMain would never run. elfcheck --module must refuse it. */
static int g_ready;

__attribute__((constructor)) static void set_ready(void)
{
	g_ready = 1;
}

int bad_module_ready(void)
{
	return g_ready;
}
