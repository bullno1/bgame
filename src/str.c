#include <bgame/str.h>

bfmt_formatter(bgame_str_t, bgame_fmt_str, bfmt_str_options_t) {
	if (!options.precision.enabled) {
		options.precision.enabled = true;
		options.precision.precision = value.len;
	}
	bfmt_print(ctx, bfmt(value.chars, options));
}
