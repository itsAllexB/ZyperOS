/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the GKD Pixel 2's battery level at a start: rk817_rest_uv
 * and rk817_start_from, taken out of the kernel patch as they stand
 * (patches/linux/9-px2-rk817-start-soc.patch) into rule.c, with
 * RK817_START_CHARGING_UA as it is now
 * (patches/linux/9-px2-rk817-wear3-charger-start.patch), the level a start
 * begins from (rk817_kept_soc, rk817_start_keeps_full and rk817_start_soc,
 * patches/linux/9-px2-rk817-wear4-kept-level.patch), the full charge a
 * start measures (rk817_learn_fcc and
 * RK817_LEARN_MAX_SOC, patches/linux/9-px2-rk817-wear.patch), the empty end
 * (rk817_empty_due and the RK817_EMPTY_ limits,
 * patches/linux/9-px2-rk817-wear2-empty.patch) and ZyperOS's BATT_EMPTY_PCT
 * (src/status.h), a full charge from another charger (rk817_external_full_due
 * and the RK817_EXT_FULL_ limits,
 * patches/linux/9-px2-rk817-wear5-external-charger.patch), a charge while off
 * (rk817_charged_while_off and RK817_OFF_CHARGE_SOC,
 * patches/linux/9-px2-rk817-wear6-off-charge.patch), and the Pixel 2's
 * OCV table, internal resistance, design minimum and maximum and charge's end
 * current, taken out of its device tree (dts/rk3326s-gkd-pixel2.dts), with
 * the R36S's design maximum, resistance and OCV table, and the voltage it
 * calls 100% (../r36s/dts/rk3326-gameconsole-r3xs.dtsi) and the clones' design
 * maximum (../r36s/dts/rk3326-gameconsole-eeclone.dts) into battery.h. plastron's
 * `make start-soc-check` makes both and runs this; no Docker, no kernel, no
 * device. Every check states the rule it holds, so a failure says which one
 * broke.
 */
#include <stdbool.h>
#include <stdio.h>

typedef long long s64;

static s64 div_s64(s64 dividend, int divisor)
{
	return dividend / divisor;
}

#include "rule.c"
#include "battery.h"

#ifndef PX2_R_UOHM
#error "no factory-internal-resistance-micro-ohms found in the Pixel 2's device tree"
#endif
#ifndef PX2_VMIN_UV
#error "no voltage-min-design-microvolt found in the Pixel 2's device tree"
#endif
#ifndef PX2_TERM_UA
#error "no charge-term-current-microamp found in the Pixel 2's device tree"
#endif
#ifndef ZYPEROS_BATT_EMPTY_PCT
#error "no BATT_EMPTY_PCT found in ZyperOS's src/status.h"
#endif
#if !defined(PX2_VMAX_UV) || !defined(R36S_VMAX_UV) || !defined(CLONE_VMAX_UV)
#error "no voltage-max-design-microvolt found in the Pixel 2's, the R36S's or the clones' device tree"
#endif
#if !defined(R36S_R_UOHM) || !defined(R36S_OCV_FULL_UV)
#error "no internal resistance or OCV table's 100% found in the R36S's device tree"
#endif

static int fails, checks;

#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

#define N_OCV ((int)(sizeof(PX2_OCV) / sizeof(PX2_OCV[0])))

/*
 * The level the OCV table gives for a voltage, as the kernel reads it
 * (power_supply_ocv2cap_simple, fixp_linear_interpolate): whole points,
 * cut, not rounded
 */
static int table2cap(const int (*t)[2], int n, int uv)
{
	int i, high, low, x0, y0, x1, y1;

	for (i = 0; i < n; i++)
		if (uv > t[i][0])
			break;
	if (i == 0)
		high = low = i;
	else if (i == n)
		high = low = i - 1;
	else
		high = (low = i) - 1;
	x0 = t[low][0];
	y0 = t[low][1];
	x1 = t[high][0];
	y1 = t[high][1];
	if (y0 == y1 || uv == x0)
		return y0;
	if (x1 == x0 || uv == x1)
		return y1;
	return y0 + (y1 - y0) * (uv - x0) / (x1 - x0);
}

static int ocv2cap(int uv)
{
	return table2cap(PX2_OCV, N_OCV, uv);
}

/* The same from the R36S's table */
static int r36s_ocv2cap(int uv)
{
	return table2cap(R36S_OCV, (int)(sizeof(R36S_OCV) / sizeof(R36S_OCV[0])), uv);
}

/* The voltage at rest for a whole level, from the table */
static int rest_at(int pct)
{
	int i;

	for (i = 0; i + 1 < N_OCV; i++)
		if (PX2_OCV[i + 1][1] <= pct) {
			int v1 = PX2_OCV[i][0], c1 = PX2_OCV[i][1];
			int v2 = PX2_OCV[i + 1][0], c2 = PX2_OCV[i + 1][1];

			return v2 + (int)((s64)(v1 - v2) * (pct - c2) / (c1 - c2));
		}
	return PX2_OCV[N_OCV - 1][0];
}

/* The sample a start takes with `ua` flowing (+ into the battery), the
 * battery at rest at `rest_uv`, its path's resistance `r_uohm` */
static int sampled(int rest_uv, int ua, int r_uohm)
{
	return rest_uv + (int)((s64)ua * r_uohm / 1000000);
}

/* One 8 s update at the empty end, as rk817_empty_cal makes it: the battery
 * at rest at `rest_true`, `ua` flowing (+ into it) through a path of
 * `r_uohm`, read and corrected with the device tree's resistance, the
 * counter at `counter` (thousandths of a percent) */
static bool update(int *run, int rest_true, int ua, int r_uohm, int counter,
		   bool plugged_in, bool held)
{
	int rest = rk817_rest_uv(sampled(rest_true, ua, r_uohm), ua, PX2_R_UOHM);

	return rk817_empty_due(run, plugged_in, held, rest, counter, ocv2cap(rest) * 1000);
}

/* The level a start begins from, as the driver makes it: where from
 * (rk817_start_from), whether the counter counts from a full charge
 * (RK817_NV_FULL), the voltage's level at rest, the counter's, and the
 * level kept before the power-off as the nvram keeps it, `left_mah` of
 * `fcc_mah` */
static int start_soc(enum rk817_start_from from, bool from_full, int voltage_soc,
		     int counter_soc, int left_mah, int fcc_mah)
{
	int kept_soc = rk817_kept_soc(left_mah, fcc_mah);
	bool keeps_full = from == RK817_START_VOLTAGE &&
			  rk817_start_keeps_full(from_full, voltage_soc) &&
			  !rk817_charged_while_off(voltage_soc, kept_soc);

	return rk817_start_soc(from, keeps_full, voltage_soc, counter_soc, kept_soc);
}

/* `n` updates the same; how many of them set the counter */
static int updates(int *run, int n, int rest_true, int ua, int r_uohm, int counter,
		   bool plugged_in, bool held)
{
	int due = 0;

	while (n-- > 0)
		due += update(run, rest_true, ua, r_uohm, counter, plugged_in, held);
	return due;
}

int main(void)
{
	int rest49 = rest_at(49), s;

	printf("start-soc-check: the device tree\n");
	CHECK(PX2_R_UOHM == 111000, "the Pixel 2's internal resistance is 111 mOhm (%d uOhm)",
	      PX2_R_UOHM);
	CHECK(N_OCV == 21 && PX2_OCV[0][1] == 100 && PX2_OCV[N_OCV - 1][1] == 0,
	      "the OCV table runs from 100 to 0%% in 21 steps (%d, %d to %d)",
	      N_OCV, PX2_OCV[0][1], PX2_OCV[N_OCV - 1][1]);
	CHECK(ocv2cap(3848000) == 50 && ocv2cap(4163000) == 85,
	      "the table reads 3.848 V as 50%% and 4.163 V as 85%% (%d, %d)",
	      ocv2cap(3848000), ocv2cap(4163000));
	CHECK(ocv2cap(rest49) == 49, "49%% at rest is %d uV, which reads 49%% (%d)",
	      rest49, ocv2cap(rest49));

	printf("start-soc-check: the voltage at rest\n");
	CHECK(rk817_rest_uv(3800000, 500000, 0) == 3800000,
	      "without a resistance, the sample as it is");
	CHECK(rk817_rest_uv(3800000, 500000, -22) == 3800000,
	      "without a resistance in the device tree (-EINVAL), the sample as it is");
	CHECK(rk817_rest_uv(3800000, 0, PX2_R_UOHM) == 3800000,
	      "with no current, the sample as it is");
	CHECK(rk817_rest_uv(3900000, 1000000, PX2_R_UOHM) == 3900000 - 111000,
	      "1 A into the battery: 111 mV under the sample (%d)",
	      rk817_rest_uv(3900000, 1000000, PX2_R_UOHM));
	CHECK(rk817_rest_uv(3800000, -300000, PX2_R_UOHM) == 3800000 + 33300,
	      "300 mA out of the battery: 33.3 mV over the sample (%d)",
	      rk817_rest_uv(3800000, -300000, PX2_R_UOHM));
	CHECK(rk817_rest_uv(3800000, -5000000, 1000000) == 3800000 + 5000000,
	      "5 A through 1 Ohm does not overflow (%d)",
	      rk817_rest_uv(3800000, -5000000, 1000000));

	printf("start-soc-check: where a start's level comes from\n");
	CHECK(rk817_start_from(true, 0, 2000000) == RK817_START_NEW,
	      "a battery new to the gauge: the sample, whatever the current");
	CHECK(rk817_start_from(false, 0, 0) == RK817_START_COUNTER,
	      "a restart: the counter");
	CHECK(rk817_start_from(false, 20, -500000) == RK817_START_COUNTER,
	      "20 min off: the counter");
	CHECK(rk817_start_from(false, 20, 2000000) == RK817_START_COUNTER,
	      "20 min off, a charger's start: the counter");
	CHECK(rk817_start_from(false, 30, 0) == RK817_START_VOLTAGE,
	      "30 min off, no current: the sample");
	CHECK(rk817_start_from(false, 120, -400000) == RK817_START_VOLTAGE,
	      "2 h off, a start from POWER under the SoC's 400 mA: the sample");
	CHECK(rk817_start_from(false, 2550, -2000000) == RK817_START_VOLTAGE,
	      "2550 min off (OFF_CNT's most), 2 A out: still the sample");
	CHECK(RK817_START_CHARGING_UA == 300000, "a charger's start is over 300 mA in (%d uA)",
	      RK817_START_CHARGING_UA);
	CHECK(RK817_START_CHARGING_UA == PX2_TERM_UA,
	      "300 mA is the charger's own end of a charge, the device tree's charge-term-current (%d uA)",
	      PX2_TERM_UA);
	CHECK(rk817_start_from(false, 30, RK817_START_CHARGING_UA) == RK817_START_VOLTAGE,
	      "30 min off, 100 mA in: the sample (the limit itself)");
	CHECK(rk817_start_from(false, 30, RK817_START_CHARGING_UA + 172) == RK817_START_CHARGER,
	      "30 min off, one step of the ADC (172 uA) over 100 mA in: the counter");
	CHECK(rk817_start_from(false, 120, 1500000) == RK817_START_CHARGER,
	      "2 h off, a charger's start at 1.5 A: the counter");

	printf("start-soc-check: starts of a battery at rest at 49%%\n");
	/* A start from POWER: the SoC draws as it starts (the figure is an
	 * example; the start's log line gives the real one) */
	s = sampled(rest49, -250000, PX2_R_UOHM);
	CHECK(ocv2cap(s) == 42, "from POWER at 250 mA out, the sample alone reads 42%% (%d)",
	      ocv2cap(s));
	CHECK(ocv2cap(rk817_rest_uv(s, -250000, PX2_R_UOHM)) == 49,
	      "from POWER at 250 mA out, the voltage at rest reads 49%% (%d)",
	      ocv2cap(rk817_rest_uv(s, -250000, PX2_R_UOHM)));
	/* A charger's start: the sample alone reads 20 points high with the
	 * device tree's resistance, more with the board's path added */
	s = sampled(rest49, 1500000, PX2_R_UOHM);
	CHECK(ocv2cap(s) >= 69, "a charger's start at 1.5 A, the sample alone reads %d%%, 20 points high",
	      ocv2cap(s));
	s = sampled(rest49, 1500000, 2 * PX2_R_UOHM);
	CHECK(ocv2cap(s) >= 85, "with the path's resistance twice the cell's, %d%%: the report's 85%% is within reach",
	      ocv2cap(s));
	CHECK(rk817_start_from(false, 120, 1500000) == RK817_START_CHARGER,
	      "so a charger's start keeps the counter instead");

	printf("start-soc-check: the full charge a start measures (9-px2-rk817-wear.patch)\n");
	CHECK(RK817_LEARN_MAX_SOC == 50000, "a start measures at 50%% or under at rest (%d)",
	      RK817_LEARN_MAX_SOC);
	CHECK(rk817_learn_fcc(1730, 1730 - 980, 30000, 1730) == 1565,
	      "980 mAh out since full, to 30%% at rest, measures 1400 mAh; the full charge goes half way to it, 1565 (%d)",
	      rk817_learn_fcc(1730, 1730 - 980, 30000, 1730));
	CHECK(rk817_learn_fcc(1730, 1730 - 1211, 30000, 1730) == 1730,
	      "a battery as new, 1211 mAh out to 30%%, measures 1730: no change (%d)",
	      rk817_learn_fcc(1730, 1730 - 1211, 30000, 1730));
	CHECK(rk817_learn_fcc(1565, 1565 - 1300, 30000, 1730) == 1648,
	      "a measure over the design's (1857 mAh) counts as the design's: 1565 goes half way to 1730 (%d)",
	      rk817_learn_fcc(1565, 1565 - 1300, 30000, 1730));
	CHECK(rk817_learn_fcc(1730, 1730 - 1500, 30000, 1730) == 0,
	      "a measure over 6/5 of the design's (2142 mAh) is not taken");
	CHECK(rk817_learn_fcc(1730, 1730 - 500, 30000, 1730) == 0,
	      "a measure under half the design's (714 mAh) is not taken");
	CHECK(rk817_learn_fcc(1730, 1730 - 700, 50000, 1730) == 1565,
	      "50%% at rest, the limit itself: 700 mAh out measures 1400 (%d)",
	      rk817_learn_fcc(1730, 1730 - 700, 50000, 1730));
	CHECK(rk817_learn_fcc(1730, 1730 - 700, 51000, 1730) == 0,
	      "51%% at rest: too little out to measure");
	CHECK(rk817_learn_fcc(1730, 100, 0, 1730) == 0,
	      "0%% at rest: the table cannot see the end, not measured");
	CHECK(rk817_learn_fcc(1730, 1800, 30000, 1730) == 0 &&
	      rk817_learn_fcc(1730, 1730, 30000, 1730) == 0,
	      "nothing out since full, or more left than full: not measured");
	CHECK(rk817_learn_fcc(1730, -1, 30000, 1730) == 0,
	      "no remaining capacity read: not measured");
	{
		/* A worn battery that holds 1400 mAh, measured at 30% at rest
		 * after each full charge, from the design's 1730 */
		int fcc = 1730, n;

		for (n = 0; n < 5; n++)
			fcc = rk817_learn_fcc(fcc, fcc - 980, 30000, 1730);
		CHECK(fcc >= 1400 && fcc <= 1415,
		      "five measures of a battery that holds 1400 mAh settle within 1%% of it (%d)", fcc);
	}
	{
		/* The level at rest as the start reads it: a battery that holds
		 * 1400 mAh, 980 out, rests at the table's 30% */
		int rest = ocv2cap(rest_at(30)) * 1000;

		CHECK(rest == 30000 && rk817_learn_fcc(1730, 1730 - 980, rest, 1730) == 1565,
		      "the OCV table's 30%% (%d uV) gives the same measure (%d)",
		      rest_at(30), rk817_learn_fcc(1730, 1730 - 980, rest, 1730));
	}

	printf("start-soc-check: the empty end (9-px2-rk817-wear2-empty.patch)\n");
	CHECK(RK817_EMPTY_REST_UV == 3550000 && RK817_EMPTY_GAP_SOC == 10000 &&
	      RK817_EMPTY_UPDATES == 3,
	      "near empty is under 3.55 V at rest, 10 points under the counter, 3 updates in a row (%d, %d, %d)",
	      RK817_EMPTY_REST_UV, RK817_EMPTY_GAP_SOC, RK817_EMPTY_UPDATES);
	CHECK(PX2_OCV[N_OCV - 2][0] == 3643000 && PX2_OCV[N_OCV - 2][1] == 5 &&
	      PX2_OCV[N_OCV - 1][0] == 3444000,
	      "the table ends at 5%% for 3.643 V and 0%% for 3.444 V, as the patch says (%d, %d)",
	      PX2_OCV[N_OCV - 2][0], PX2_OCV[N_OCV - 1][0]);
	CHECK(ocv2cap(RK817_EMPTY_REST_UV) == 2 && ocv2cap(RK817_EMPTY_REST_UV - 1) <= ZYPEROS_BATT_EMPTY_PCT,
	      "under 3.55 V at rest the table reads %d%% or less, at ZyperOS's BATT_EMPTY_PCT (%d), so the level set powers off",
	      ocv2cap(RK817_EMPTY_REST_UV - 1), ZYPEROS_BATT_EMPTY_PCT);
	CHECK(RK817_EMPTY_REST_UV - PX2_VMIN_UV >= 100000 && RK817_EMPTY_REST_UV > PX2_OCV[N_OCV - 1][0],
	      "3.55 V is %d mV over the design's minimum (%d mV) and over the table's 0%%",
	      (RK817_EMPTY_REST_UV - PX2_VMIN_UV) / 1000, PX2_VMIN_UV / 1000);
	{
		int run = 0, due;

		/* A worn battery at its real end: at rest at 2%, the counter
		 * still at 32%, a game drawing 400 mA */
		due = updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 32000, false, false);
		CHECK(due == 0, "a real empty: not on the first two updates");
		CHECK(update(&run, rest_at(2), -400000, PX2_R_UOHM, 32000, false, false),
		      "a real empty: the third in a row sets the counter to the voltage's level");
		CHECK(ocv2cap(rk817_rest_uv(sampled(rest_at(2), -400000, PX2_R_UOHM), -400000, PX2_R_UOHM)) == 2,
		      "a real empty: the level set is 2%%, where ZyperOS powers off");
		CHECK(run == 0 && updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 32000, false, false) == 0,
		      "after it, the run starts again from nothing");

		/* The same on a worn path: twice the device tree's resistance */
		run = 0;
		due = updates(&run, 3, rest_at(1), -500000, 2 * PX2_R_UOHM, 32000, false, false);
		CHECK(due == 1, "a real empty on a path twice the device tree's, at 500 mA: set on the third");

		/* Spikes: one or two updates under, then one over */
		run = 0;
		due = updates(&run, 1, rest_at(2), -400000, PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 1, rest_at(40), -400000, PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 1, rest_at(40), -400000, PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 60000, false, false);
		CHECK(due == 0, "spikes: one, two and two updates under 3.55 V with one over between, never three in a row: nothing set");
		/* A sag the resistance does not explain: 1.5 A through four
		 * times the device tree's, at 40% at rest, for two updates */
		run = 0;
		due = updates(&run, 2, rest_at(40), -1500000, 4 * PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 1, rest_at(40), -300000, PX2_R_UOHM, 60000, false, false);
		CHECK(due == 0, "a sag of two updates at 40%% (1.5 A, four times the resistance), then a light load: nothing set");

		/* A sag under load at mid charge: the voltage at rest stays
		 * over 3.55 V, however long */
		run = 0;
		due = updates(&run, 20, rest_at(50), -1000000, 2 * PX2_R_UOHM, 90000, false, false);
		CHECK(due == 0, "50%% at rest, 1 A through twice the device tree's resistance, 20 updates: nothing set");
		due = updates(&run, 20, rest_at(20), -1200000, 2 * PX2_R_UOHM, 60000, false, false);
		CHECK(due == 0, "20%% at rest, 1.2 A through twice the device tree's resistance (%d mV read), 20 updates: nothing set",
		      sampled(rest_at(20), -1200000, 2 * PX2_R_UOHM) / 1000);

		/* The gap: 10 points or more */
		run = 0;
		due = updates(&run, 6, rest_at(2), 0, PX2_R_UOHM, 11999, false, false);
		CHECK(due == 0, "a counter under 10 points over the voltage's 2%%: nothing set");
		due = updates(&run, 3, rest_at(2), 0, PX2_R_UOHM, 12000, false, false);
		CHECK(due == 1, "10 points over: set on the third");
		run = 0;
		due = updates(&run, 6, rest_at(2), -400000, PX2_R_UOHM, 3000, false, false);
		CHECK(due == 0, "a counter that is right (3%% against 2%%): nothing set");

		/* Never on the cable, never held at the charge limit */
		run = 0;
		due = updates(&run, 6, rest_at(2), 500000, PX2_R_UOHM, 60000, true, false);
		CHECK(due == 0, "on the cable: nothing set");
		due = updates(&run, 6, rest_at(2), -100000, PX2_R_UOHM, 60000, true, true);
		CHECK(due == 0, "held at the charge limit: nothing set");
		run = 0;
		due = updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 60000, false, false);
		due += updates(&run, 1, rest_at(2), 500000, PX2_R_UOHM, 60000, true, false);
		due += updates(&run, 2, rest_at(2), -400000, PX2_R_UOHM, 60000, false, false);
		CHECK(due == 0, "two updates, the cable in and out, two more: the cable starts the run again");
	}
	{
		/* The learn at the empty end: a battery that holds 1200 mAh,
		 * counted from the design's 1730 since a full charge. At rest at
		 * 2%, 1176 mAh went out; the counter says 554 mAh are left. */
		int fcc = 1730, left = 1730 - 1176, run = 0;

		CHECK(updates(&run, 3, rest_at(2), -400000, PX2_R_UOHM, left * 100000 / fcc, false, false) == 1 &&
		      rk817_learn_fcc(fcc, left, 2000, 1730) == 1465,
		      "the empty end of a battery that holds 1200 mAh: 1176 mAh out to 2%% at rest measures 1200, the full charge goes half way, 1465 (%d)",
		      rk817_learn_fcc(fcc, left, 2000, 1730));
		fcc = 1465;
		left = fcc - 1176;
		CHECK(updates(&run, 3, rest_at(2), -400000, PX2_R_UOHM, left * 100000 / fcc, false, false) == 1 &&
		      rk817_learn_fcc(fcc, left, 2000, 1730) == 1333,
		      "the next empty end, the counter still %d%%: 1333 (%d)",
		      left * 100 / fcc, rk817_learn_fcc(fcc, left, 2000, 1730));
		fcc = 1333;
		left = fcc - 1176;
		CHECK(updates(&run, 6, rest_at(2), -400000, PX2_R_UOHM, left * 100000 / fcc, false, false) == 0,
		      "at 1333 the counter is under 10 points over at the empty end (%d%%): left to the start's measure and the launcher's voltage rule",
		      left * 100 / fcc);
		CHECK(rk817_learn_fcc(1730, 554, 0, 1730) == 0,
		      "an empty end at 0%% at rest sets the counter but does not measure");
	}

	printf("start-soc-check: a charger's start (9-px2-rk817-wear3-charger-start.patch)\n");
	{
		/* A player's Pixel 2 on ZyperOS 1.0.6 (its logs, 2026-11-20), each
		 * start as the kernel said it, oldest first: the minutes off, the
		 * sample in mV and mA, the counter's level then, and the level the
		 * start must begin from. Its starts from POWER read +108 to +114
		 * mA with no cable in (the launcher said "off the charger" at the
		 * one that read 0%), so each after 30 minutes or more off was a
		 * charger's start under the old 100 mA, kept the counter, and the
		 * counter's fall while off piled up. */
		static const struct {
			const char *log;
			int off_min, mv, ma, counter, want_from, want_pct;
		} z[] = {
			{ "log.9", 30, 4132, 109, 38, RK817_START_VOLTAGE, 81 },
			{ "log.8", 0, 4128, 108, 37, RK817_START_COUNTER, 37 },
			{ "log.7", 640, 4114, 113, 0, RK817_START_VOLTAGE, 79 },
			{ "log.6", 0, 4328, 1796, 0, RK817_START_COUNTER, 0 },
			{ "log.5", 0, 4295, 110, 100, RK817_START_COUNTER, 100 },
			{ "log.4", 40, 4287, 114, 93, RK817_START_VOLTAGE, 94 },
			{ "log.3", 0, 4280, 113, 93, RK817_START_COUNTER, 93 },
			{ "log.2", 260, 4271, 110, 64, RK817_START_VOLTAGE, 93 },
			{ "log.1", 280, 4266, 110, 38, RK817_START_VOLTAGE, 93 },
			{ "log", 70, 4270, 113, 30, RK817_START_VOLTAGE, 93 },
		};
		int i;

		for (i = 0; i < (int)(sizeof z / sizeof z[0]); i++) {
			int ua = z[i].ma * 1000;
			int rest = rk817_rest_uv(z[i].mv * 1000, ua, PX2_R_UOHM);
			enum rk817_start_from from = rk817_start_from(false, z[i].off_min, ua);
			/* What was kept before the power-off is not in these logs:
			 * the counter's level stands in for it */
			int soc = start_soc(from, false, ocv2cap(rest) * 1000, z[i].counter * 1000,
					    z[i].counter * 1730 / 100, 1730);

			CHECK(from == (enum rk817_start_from)z[i].want_from && (soc + 500) / 1000 == z[i].want_pct,
			      "the player's %s, %d min off, %d mV at %d mA, counter %d%%: %s, %d%% (%d%%)",
			      z[i].log, z[i].off_min, z[i].mv, z[i].ma, z[i].counter,
			      z[i].want_from == RK817_START_VOLTAGE ? "from the voltage" : "the counter",
			      z[i].want_pct, (soc + 500) / 1000);
		}
		CHECK(rk817_start_from(false, 640, 113000) == RK817_START_VOLTAGE &&
		      ocv2cap(rk817_rest_uv(4114000, 113000, PX2_R_UOHM)) > ZYPEROS_BATT_EMPTY_PCT,
		      "the start that read 0%% and powered off reads 79%%, over ZyperOS's BATT_EMPTY_PCT (%d%%)",
		      ZYPEROS_BATT_EMPTY_PCT);
	}
	CHECK(RK817_START_CHARGING_UA >= 2 * 114000,
	      "300 mA is over twice the most a start from POWER read with no cable in (+114 mA)");
	CHECK(rk817_start_from(false, 120, -55000) == RK817_START_VOLTAGE,
	      "another Pixel 2's start from POWER, -55 mA, 2 h off: from the voltage, as before");
	CHECK(rk817_start_from(false, 30, 1796000) == RK817_START_CHARGER &&
	      rk817_start_from(false, 30, 1500000) == RK817_START_CHARGER,
	      "a cable's start at 1796 mA (the player's log.6) or 1.5 A after 30 min off: a charger's start");
	s = sampled(rest49, RK817_START_CHARGING_UA, 2 * PX2_R_UOHM);
	CHECK(rk817_rest_uv(s, RK817_START_CHARGING_UA, PX2_R_UOHM) - rest49 <= 33300,
	      "at 300 mA, a path twice the device tree's resistance leaves 33 mV at most in the voltage at rest (%d uV)",
	      rk817_rest_uv(s, RK817_START_CHARGING_UA, PX2_R_UOHM) - rest49);
	{
		/* The 1.0.5 report (85% when turned off, 49% two hours later): a
		 * cable's start at 1.5 A after 2 h off, at 49% at rest, the path's
		 * resistance twice the device tree's. Kept before the power-off:
		 * 49%, 848 mAh of 1730. The counter fell about 100 mA for the two
		 * hours off, 200 mAh, to 37%. */
		int ua = 1500000, left = 848, fcc = 1730;
		int rest = rk817_rest_uv(sampled(rest49, ua, 2 * PX2_R_UOHM), ua, PX2_R_UOHM);
		enum rk817_start_from from = rk817_start_from(false, 120, ua);
		int counter = (left - 200) * 100000 / fcc;
		int soc = start_soc(from, false, ocv2cap(rest) * 1000, counter, left, fcc);

		CHECK(from == RK817_START_CHARGER && ocv2cap(rest) >= 65,
		      "the 1.0.5 case: a charger's start, its sample still reading high (%d%%)", ocv2cap(rest));
		CHECK((soc + 500) / 1000 == 49,
		      "the 1.0.5 case: the level kept before the power-off, 49%%, not the sample's %d%% nor the drifted counter's %d%% (%d%%)",
		      ocv2cap(rest), (counter + 500) / 1000, (soc + 500) / 1000);
	}
	CHECK(start_soc(RK817_START_CHARGER, false, 85000, 2000, 1038, 1730) == 60000,
	      "a cable's start after six hours off: the level kept (1038 of 1730 mAh, 60%%), not the counter 35 points under it");
	CHECK(start_soc(RK817_START_CHARGER, false, 85000, 37000, -1, 1730) == 37000,
	      "a charger's start with no level kept: the counter's");
	CHECK(start_soc(RK817_START_CHARGER, false, 85000, 37000, 1900, 1730) == 100000,
	      "a level kept over the full charge reads 100%%");
	CHECK(start_soc(RK817_START_CHARGER, false, 85000, 37000, 800, 0) == 37000,
	      "with no full charge to read it against, the counter's");
	CHECK(start_soc(RK817_START_VOLTAGE, false, 85000, 37000, 1038, 1730) == 85000 &&
	      start_soc(RK817_START_NEW, false, 85000, 37000, 1038, 1730) == 85000,
	      "a start from the voltage, and a battery new to the gauge: the voltage's");
	CHECK(start_soc(RK817_START_CHARGER, false, 0, 0, 65535, 1730) == 100000,
	      "the largest level kept (65535 mAh) does not overflow");

	printf("start-soc-check: the level kept over a power-off, and after a full charge (9-px2-rk817-wear4-kept-level.patch)\n");
	{
		/* A player's Pixel 2 on ZyperOS 1.1.1 (its logs, 2026-12-06 and
		 * 07), each start as the kernel said it, oldest first: the
		 * minutes off, the sample in mV and mA, the counter's level, the
		 * level kept before the power-off in mAh (from the line's whole
		 * percent, or the mAh out since full where the second line gives
		 * them), whether the counter counted from a full charge (the
		 * second line), the level 1.1.1 began from (the line's own) and
		 * the level the start must begin from. Then another Pixel 2 (its
		 * logs, 2026-12-01), charged full and off for 320 minutes, and a
		 * third, off 760 minutes, not counting from a full charge. */
		static const struct {
			const char *log;
			int off_min, mv, ma, counter, kept_mah;
			bool from_full;
			int was_pct, want_pct;
		} d[] = {
			{ "crash-20261206", 360, 4285, -43, 48, 1644, false, 96, 96 },
			{ "log.9", 260, 4299, -42, 69, 1678, false, 97, 97 },
			{ "log.7", 0, 4291, -46, 100, 1730, true, 100, 100 },
			{ "log.6", 40, 4294, -45, 94, 1730 - 3, true, 97, 100 },
			{ "log.5", 10, 4259, -46, 92, 1609, false, 92, 93 },
			{ "log.4", 0, 3990, 1759, 31, 536, false, 31, 31 },
			{ "log.2", 0, 4284, -49, 100, 1730, true, 100, 100 },
			{ "log.1", 10, 4279, -46, 98, 1730, true, 98, 100 },
			{ "another's", 320, 4283, 18, 56, 1730 - 1, true, 95, 100 },
			{ "a third's", 760, 4294, -18, 92, 1522, false, 96, 96 },
		};
		int i;

		for (i = 0; i < (int)(sizeof d / sizeof d[0]); i++) {
			int ua = d[i].ma * 1000;
			int rest = rk817_rest_uv(d[i].mv * 1000, ua, PX2_R_UOHM);
			enum rk817_start_from from = rk817_start_from(false, d[i].off_min, ua);
			int soc = start_soc(from, d[i].from_full, ocv2cap(rest) * 1000,
					    d[i].counter * 1000, d[i].kept_mah, 1730);

			CHECK((soc + 500) / 1000 == d[i].want_pct,
			      "the player's %s, %d min off, %d mV at %d mA (%d%% at rest), counter %d%%, kept %d%%%s: %d%%, where 1.1.1 began from %d%% (%d%%)",
			      d[i].log, d[i].off_min, d[i].mv, d[i].ma, ocv2cap(rest), d[i].counter,
			      (rk817_kept_soc(d[i].kept_mah, 1730) + 500) / 1000,
			      d[i].from_full ? ", counting from a full charge" : "",
			      d[i].want_pct, d[i].was_pct, (soc + 500) / 1000);
		}
		CHECK(ocv2cap(rk817_rest_uv(4294000, -45000, PX2_R_UOHM)) == 97 &&
		      ocv2cap(rk817_rest_uv(4283000, 18000, PX2_R_UOHM)) == 95,
		      "the OCV table reads a battery the charger filled, rested, as 97%% and 95%% (%d, %d): its 100%% is %d mV",
		      ocv2cap(rk817_rest_uv(4294000, -45000, PX2_R_UOHM)),
		      ocv2cap(rk817_rest_uv(4283000, 18000, PX2_R_UOHM)), PX2_OCV[0][0] / 1000);
		CHECK(rk817_start_keeps_full(true, ocv2cap(rk817_rest_uv(4294000, -45000, PX2_R_UOHM)) * 1000),
		      "log.6's start keeps counting from the full charge, so a later start at 50%% or under can measure it");
		CHECK(start_soc(RK817_START_VOLTAGE, false, 97000, 94000, 1727, 1730) == 97000,
		      "the same start not counting from a full charge: the voltage's, as before");
	}
	CHECK(!rk817_start_keeps_full(true, RK817_LEARN_MAX_SOC) &&
	      rk817_start_keeps_full(true, RK817_LEARN_MAX_SOC + 1000),
	      "counting from a full charge, at 50%% at rest the start measures it and takes the voltage's level; at 51%% it keeps the level kept");
	CHECK(!rk817_start_keeps_full(false, 97000), "not counting from a full charge: the voltage's");
	CHECK(start_soc(RK817_START_VOLTAGE, true, 49000, 30000, 1730 - 900, 1730) == 49000,
	      "counting from a full charge, 49%% at rest: the voltage's level, where the start measures the full charge (rk817_learn_fcc)");
	CHECK(start_soc(RK817_START_COUNTER, false, 0, 37000, 1038, 1730) == 60000,
	      "a start after a short time off: the level kept (60%%), not the counter that fell while off (37%%)");
	CHECK(start_soc(RK817_START_COUNTER, false, 0, 55000, 692, 1730) == 55000 &&
	      start_soc(RK817_START_CHARGER, false, 0, 70000, 692, 1730) == 70000,
	      "the counter over the level kept (40%%), a charge while off (an R36S on its DC charger): the counter's");
	CHECK(start_soc(RK817_START_COUNTER, false, 0, 120000, 1730, 1730) == 100000,
	      "a counter over the full charge reads 100%%");
	{
		/* The counter a start sets from the level (charge_mah = soc *
		 * fcc / 100 / 1000, cut, as the driver writes Q_INIT) is the
		 * level kept again, to the mAh, for every level kept of a full
		 * charge measured or not */
		static const int fcc[] = { 1730, 1565, 1400, 1333, 3000, 3380 };
		int f, left, off = 0;

		for (f = 0; f < (int)(sizeof fcc / sizeof fcc[0]); f++)
			for (left = 0; left <= fcc[f]; left++)
				off += rk817_kept_soc(left, fcc[f]) * fcc[f] / 100 / 1000 != left;
		CHECK(off == 0, "the level kept gives the counter back its mAh, every one of 0 to the full charge (%d differ)", off);
	}
	{
		/* The walk down: from log.6's full charge, on for a few seconds
		 * (1 mAh) and off again for 15 minutes, ten times. The counter
		 * falls while off at the rate the player's log.9 shows, 28
		 * points (484 mAh) in 260 to 269 minutes: 1826 uAh a minute,
		 * about 110 mA. */
		int kept = 1730 - 3, counter_only = kept * 1000, n, soc = 0;
		enum rk817_start_from from = rk817_start_from(false, 10, -46000);

		for (n = 0; n < 10; n++) {
			int counter = (kept * 1000 - 15 * 1826) * 100 / 1730;

			soc = start_soc(from, true, 0, counter, kept, 1730);
			kept = soc * 1730 / 100000 - 1;
			counter_only -= 15 * 1826 + 1000;
		}
		CHECK(from == RK817_START_COUNTER && (soc + 500) / 1000 == 99 && kept == 1730 - 3 - 10,
		      "ten times off for 15 minutes: %d%%, %d mAh, only what the seconds on used; the counter alone walks down to %d%%",
		      (soc + 500) / 1000, kept, counter_only / 1730 / 10);
	}

	printf("start-soc-check: a full charge from another charger (9-px2-rk817-wear5-external-charger.patch)\n");
	CHECK(RK817_EXT_FULL_UA == 500000 && RK817_EXT_FULL_UPDATES == 3,
	      "over the design's maximum with under 500 mA going in, on 3 updates in a row (%d, %d)",
	      RK817_EXT_FULL_UA, RK817_EXT_FULL_UPDATES);
	CHECK(R36S_VMAX_UV == 4100000 && CLONE_VMAX_UV == 4100000 && PX2_VMAX_UV == 4333000,
	      "the design's maximum is 4.1 V on the R36S and its clones, 4.333 V on the Pixel 2 (%d, %d, %d)",
	      R36S_VMAX_UV, CLONE_VMAX_UV, PX2_VMAX_UV);
	CHECK(rk817_rest_uv(R36S_VMAX_UV + 1000, RK817_EXT_FULL_UA - 1000, R36S_R_UOHM) >= R36S_OCV_FULL_UV,
	      "at the rule's edge (4.101 V with 499 mA going in, through the R36S's %d mOhm) the battery at rest is at or over the %d mV the R36S's own table calls 100%%",
	      R36S_R_UOHM / 1000, R36S_OCV_FULL_UV / 1000);
	{
		int run = 0, n, due;

		/* An R36S on its DC port, its own charger near the end of its
		 * constant voltage: the RK817's charger off with no input */
		CHECK(!rk817_external_full_due(&run, false, 4170000, 300000, R36S_VMAX_UV) &&
		      !rk817_external_full_due(&run, false, 4172000, 280000, R36S_VMAX_UV),
		      "the R36S near its charge's end: not on the first two updates");
		CHECK(rk817_external_full_due(&run, false, 4174000, 260000, R36S_VMAX_UV),
		      "the R36S near its charge's end: the third in a row is a full charge");
		CHECK(run == 0, "after it, the run starts again from nothing (%d)", run);

		/* Its charge's middle: +0.74 A at 4.05 V, measured on an R36S at
		 * 86% (docs/devices/r36s.md, Charging) */
		for (due = 0, n = 0; n < 10; n++)
			due += rk817_external_full_due(&run, false, 4050000, 740000, R36S_VMAX_UV);
		CHECK(due == 0, "the R36S mid-charge (4.05 V, 740 mA in): never (%d of 10)", due);
		for (due = 0, n = 0; n < 10; n++)
			due += rk817_external_full_due(&run, false, 4150000, 600000, R36S_VMAX_UV);
		CHECK(due == 0, "over 4.1 V with 500 mA or more going in: never (%d of 10)", due);
		for (due = 0, n = 0; n < 10; n++)
			due += rk817_external_full_due(&run, false, 4090000, 200000, R36S_VMAX_UV);
		CHECK(due == 0, "under the design's maximum: never (%d of 10)", due);
		for (due = 0, n = 0; n < 10; n++)
			due += rk817_external_full_due(&run, false, 4150000, -200000, R36S_VMAX_UV);
		CHECK(due == 0, "the battery giving to a game, the charge over: never (%d of 10)", due);

		/* Two near the end, then a game's draw over the charger, then
		 * two more: never 3 in a row */
		due = rk817_external_full_due(&run, false, 4170000, 300000, R36S_VMAX_UV);
		due += rk817_external_full_due(&run, false, 4170000, 300000, R36S_VMAX_UV);
		due += rk817_external_full_due(&run, false, 4120000, -150000, R36S_VMAX_UV);
		due += rk817_external_full_due(&run, false, 4170000, 300000, R36S_VMAX_UV);
		due += rk817_external_full_due(&run, false, 4170000, 300000, R36S_VMAX_UV);
		CHECK(due == 0, "a run broken by one update with the battery giving starts again (%d)", due);
		run = 0;

		/* The RK817's own charger at work or its input there: a Pixel 2
		 * near its end (4.35 V), an R36S clone in its constant voltage
		 * (4.19 V at +343 to +397 mA, a clone's logs) */
		for (due = 0, n = 0; n < 10; n++) {
			due += rk817_external_full_due(&run, true, 4340000, 200000, PX2_VMAX_UV);
			due += rk817_external_full_due(&run, true, 4190000, 350000, CLONE_VMAX_UV);
		}
		CHECK(due == 0, "on the RK817's own charger (a Pixel 2, a clone): never, CHARGE_FINISH says it there (%d of 20)", due);

		/* A clone's cable pulled in its constant voltage: the RK817's
		 * input gone, its average current still going in for one
		 * update, then the game's draw */
		due = rk817_external_full_due(&run, false, 4190000, 50000, CLONE_VMAX_UV);
		for (n = 0; n < 5; n++)
			due += rk817_external_full_due(&run, false, 4100000 - n * 20000, -300000, CLONE_VMAX_UV);
		CHECK(due == 0, "a clone's cable pulled near its end: not a full charge (%d)", due);
		CHECK(!rk817_external_full_due(&run, false, 4300000, 0, R36S_VMAX_UV),
		      "nothing going in (0 mA): never");
	}

	printf("start-soc-check: a charge while off, after a full charge (9-px2-rk817-wear6-off-charge.patch)\n");
	{
		/* R36S starts as the kernel said them (players' logs, 1.1.1 to
		 * 1.1.2, 2026-12): the minutes off, the sample in mV and mA, the
		 * counter's level, the level kept, whether the counter counted
		 * from a full charge, and the level the start must begin from. */
		static const struct {
			const char *what;
			int off_min, mv, ma, counter, kept;
			bool from_full;
			int rest_pct, want_pct;
		} r[] = {
			/* Charged while off, the cable out at the start */
			{ "charged while off", 200, 4154, -66, 0, 21, false, 100, 100 },
			{ "charged while off", 90, 4026, -73, 0, 8, false, 100, 100 },
			/* The same two with a full charge marked before them */
			{ "charged while off", 200, 4154, -66, 0, 21, true, 100, 100 },
			{ "charged while off", 90, 4026, -73, 0, 8, true, 100, 100 },
			/* Not charged while off */
			{ "off", 170, 4048, -63, 72, 89, true, 100, 89 },
			{ "off", 40, 4072, -65, 85, 89, true, 100, 89 },
			{ "off", 1350, 4053, -38, 0, 94, true, 100, 94 },
			{ "off", 70, 3986, -63, 77, 94, true, 98, 94 },
			{ "off", 60, 4002, -86, 84, 96, true, 100, 96 },
			{ "off", 880, 4088, -34, 40, 100, true, 100, 100 },
			/* Restarted on the charger: the sample reads up to 56
			 * points over a level that had no time to change */
			{ "restarted on the charger", 0, 3962, 1434, 21, 21, false, 54, 21 },
			{ "restarted on the charger", 0, 4049, 1446, 7, 8, false, 64, 8 },
			{ "restarted on the charger", 0, 4100, 789, 73, 73, false, 86, 73 },
			/* Started on the charger after a long time off (an R36S
			 * Plus): 28% kept, 61% by a sample as high as those. From
			 * 28% it counted 59 points, 1888 mAh, to the charge's end,
			 * where 39 points would have been left from 61%. */
			{ "started on the charger", 490, 3973, 1189, 0, 28, false, 61, 28 },
			{ "started on the charger", 640, 4152, 337, 0, 95, true, 100, 95 },
		};
		int i;

		for (i = 0; i < (int)(sizeof r / sizeof r[0]); i++) {
			int ua = r[i].ma * 1000;
			int rest = r36s_ocv2cap(rk817_rest_uv(r[i].mv * 1000, ua, R36S_R_UOHM));
			enum rk817_start_from from = rk817_start_from(false, r[i].off_min, ua);
			int soc = start_soc(from, r[i].from_full, rest * 1000, r[i].counter * 1000,
					    r[i].kept * 10, 1000);

			/* The log's mV and mA are whole, so a point either way */
			CHECK(rest >= r[i].rest_pct - 1 && rest <= r[i].rest_pct + 1 &&
			      (soc + 500) / 1000 == r[i].want_pct,
			      "an R36S %s, %d min, %d mV at %d mA (%d%% at rest, logged %d%%), counter %d%%, kept %d%%%s: %d%% (%d%%)",
			      r[i].what, r[i].off_min, r[i].mv, r[i].ma, rest, r[i].rest_pct,
			      r[i].counter, r[i].kept, r[i].from_full ? ", counting from a full charge" : "",
			      r[i].want_pct, (soc + 500) / 1000);
		}
	}
	CHECK(!rk817_charged_while_off(100000, 80001) && rk817_charged_while_off(100000, 80000),
	      "20 points over the level kept is a charge while off, under it is not");
	CHECK(!rk817_charged_while_off(100000, -1), "no level kept: nothing to compare");
	CHECK(!rk817_charged_while_off(95000, 100000) && !rk817_charged_while_off(97000, 100000),
	      "a Pixel 2 charged full rests under the level kept: no charge while off");

	printf("start-soc-check: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
