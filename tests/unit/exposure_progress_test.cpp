// ExposureProgress: the elapsed time of the exposures of a batch, with the updates the Imager Agent sends.

#include <stdio.h>
#include "exposureprogress.h"

static int passed = 0, failed = 0;

#define CHECK(condition) do { \
	if (condition) { \
		passed++; \
	} else { \
		failed++; \
		fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); \
	} \
} while (0)

int main() {
	const int CAPTURING = INDIGO_IMAGER_PHASE_CAPTURING, WAITING = INDIGO_IMAGER_PHASE_WAITING;
	ExposureProgress progress;
	for (int batch = 0; batch < 2; batch++) {
		CHECK(progress.elapsed(CAPTURING, 1, 2, 0) == 0);	// announced, it does not jump to the end
		CHECK(progress.elapsed(CAPTURING, 1, 2, 2) == 0);
		CHECK(progress.elapsed(CAPTURING, 1, 2, 1) == 1);
		CHECK(progress.elapsed(CAPTURING, 1, 2, 0) == 2);	// the end
		CHECK(progress.elapsed(CAPTURING, 1, 2, 0) == 2);
		CHECK(progress.elapsed(INDIGO_IMAGER_PHASE_DITHERING, 1, 2, 0) == 2);
		CHECK(progress.elapsed(WAITING, 1, 2, 0) == 2);
		// the next frame, also without a phase between them
		CHECK(progress.elapsed(CAPTURING, 2, 2, 0) == 0);
		CHECK(progress.elapsed(CAPTURING, 2, 2, 2) == 0);
		CHECK(progress.elapsed(CAPTURING, 2, 2, 0) == 2);
		CHECK(progress.elapsed(CAPTURING, 3, 2, 0) == 0);
		CHECK(progress.elapsed(CAPTURING, 3, 2, 2) == 0);
		CHECK(progress.elapsed(WAITING, 3, 2, 0) == 2);
	}
	// connected in the middle of an exposure
	ExposureProgress late;
	CHECK(late.elapsed(CAPTURING, 7, 10, 4) == 6);
	printf("  exposure_progress_test: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 0;
}
