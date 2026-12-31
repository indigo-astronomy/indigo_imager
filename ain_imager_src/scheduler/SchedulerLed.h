// Copyright (c) 2026 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license' (see LICENSE.md).
//
// THIS SOFTWARE IS PROVIDED BY THE AUTHORS 'AS IS' AND ANY EXPRESS
// OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
// WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
// DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE
// GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
// WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
// NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
// SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#ifndef __SCHEDULERLED_H
#define __SCHEDULERLED_H

#include <QIcon>
#include <QString>
#include "SchedulerProperty.h"

/* The light of a SchedulerState, as an icon and as an image in a rich text. */

inline QIcon scheduler_led(int state) {
	// loaded once: a list of a thousand tasks has a light on every row
	static const QIcon green(":resource/led-green.png"), orange(":resource/led-orange.png"), red(":resource/led-red.png"), grey(":resource/led-grey.png");
	switch (state) {
		case SCHEDULER_OK: return green;
		case SCHEDULER_BUSY: return orange;
		case SCHEDULER_ALERT: return red;
		default: return grey;
	}
}

inline QString scheduler_led_html(int state) {
	const char *color = state == SCHEDULER_OK ? "green" : state == SCHEDULER_BUSY ? "orange" : state == SCHEDULER_ALERT ? "red" : "grey";
	return QString("<img src=\":resource/led-%1.png\">").arg(color);
}

#endif // __SCHEDULERLED_H
