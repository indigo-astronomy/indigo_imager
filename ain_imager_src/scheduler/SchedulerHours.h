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

#ifndef __SCHEDULERHOURS_H
#define __SCHEDULERHOURS_H

#include <QString>

/* The observing time of the project accounting, in seconds, as the user reads and types it and as the
   Scheduler Agent takes it. */
namespace SchedulerHours {
	const int MAX_HOURS = 100000;

	/* "12h30", as the agent writes it; signed: "+0h15" for a time above zero */
	QString text(qint64 seconds, bool sign = false);
	/* decimal hours for a request, "12.5"; every whole second comes back the same */
	QString decimal(qint64 seconds);
	/* the time the user typed: "12.5", "12,5", "12h30", "12h", "30m", "1h30m" or "12:30", with a sign when it is
	   allowed; false for anything else or more than MAX_HOURS */
	bool parse(const QString& text, qint64 *seconds, bool sign = false);
}

#endif // __SCHEDULERHOURS_H
