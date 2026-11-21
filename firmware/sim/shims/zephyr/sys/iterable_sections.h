/* Host simulator shim for <zephyr/sys/iterable_sections.h> */
#ifndef SIM_ZEPHYR_ITERABLE_SECTIONS_H_
#define SIM_ZEPHYR_ITERABLE_SECTIONS_H_

struct watch_app_api;
void sim_register_watch_app(const char *sym_name, const struct watch_app_api *app);

#define STRUCT_SECTION_ITERABLE(struct_type, _sym) \
	static const struct struct_type _sym; \
	static void __attribute__((constructor)) _sim_reg_##_sym(void) \
	{ \
		sim_register_watch_app(#_sym, &_sym); \
	} \
	static const struct struct_type _sym

#endif /* SIM_ZEPHYR_ITERABLE_SECTIONS_H_ */
