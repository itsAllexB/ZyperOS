/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's facts for the log pack's hardware report
 * (src/hwreport.h): its panel, with which of TrimUI's nine modules the
 * kernel found on it (plastron's board/smartpros kernel patch 0002 says it
 * in the kernel's log), its inputs, the GPU driver's own line (Panfrost's
 * "mali-g57 id") and the GL it gave the launcher, its Wi-Fi chip, and the
 * start's marks: U-Boot's own times, the root,
 * ZyperOS's first frame (/tmp/boot-times), so the first tester's log has the
 * boot's real numbers. */
#include "hwfacts.h"

#include <string.h>

void plat_hw_facts(hw_facts *f)
{
	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	hwf_builtin_panel(f, NULL);
	hwf_common(f);
#ifdef __linux__
	static char klog[1 << 18];
	char line[160];

	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "panel module ", line, sizeof line))
		hwf_builtin_panel(f, line);
	if (hw_klog_line(klog, "mali", line, sizeof line))
		hwf_copy(f->gpu_kernel, sizeof f->gpu_kernel, line);
#endif
}
