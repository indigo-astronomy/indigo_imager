// Copyright (c) 2026 Rumen G.Bogdanovski
// All rights reserved.
//
// You can use this software under the terms of 'INDIGO Astronomy
// open-source license'
// (see https://github.com/indigo-astronomy/indigo/blob/master/LICENSE.md).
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

#ifndef __SCHEDULERORBIT_H
#define __SCHEDULERORBIT_H

#include <QString>

/* The value of @orbit as the Scheduler Agent reads it (indigo_agent_scheduler_header.c and
   indigocat_orbit.c): one line of MPCORB.DAT or CometEls.txt, split at blanks, or the elements
   by keyword, 'q AU e ecc i deg node deg peri deg T date [epoch date]' or
   'a AU e ecc i deg node deg peri deg M deg epoch date', a date YYYY-MM-DD.ddd in TT or a
   julian date. Ain only checks and describes it: the agent computes the positions. */
struct SchedulerOrbit {
	enum Kind { Invalid, Asteroid, Comet, Perihelion, MeanAnomaly };

	Kind kind = Invalid;
	QString designation;	// the first columns of an MPC line, empty for the keyword forms
	QString name;			// the name columns of an MPC line, "(433) Eros" or "12P/Pons-Brooks", empty without
	double q = 0;			// perihelion distance, AU
	double e = 0;
	double i = 0;			// degrees
	double node = 0;		// longitude of the ascending node, degrees
	double peri = 0;		// argument of the perihelion, degrees
	double a = 0;			// semi-major axis, AU, with the mean anomaly: MPCORB.DAT and the a form
	double m = 0;			// mean anomaly at the epoch, degrees, with a
	double tp = 0;			// julian date of the perihelion: CometEls.txt and the q form
	double epoch = 0;		// julian date of the elements, 0 without
	QString error;			// why it is not an orbit, the part and what it should be

	static SchedulerOrbit parse(const QString& value);
	bool valid() const { return kind != Invalid; }
	/* "comet 12P/Pons-Brooks: q 0.782 AU, e 0.955, i 74.1°, epoch 2026-12-21" */
	QString summary() const;
	/* the elements in the form of the kind: perihelionText() of a comet and the q form, meanAnomalyText() of the others */
	QString keywordText() const;
	/* the days from the epoch to the julian date, 0 without an epoch */
	double daysFromEpoch(double jd) const;
	/* the warning that the epoch is too long before or after the julian date, empty when it is not */
	QString epochWarning(double jd) const;

	/* the julian date of a calendar date, the day with its fraction, as indigocat_calendar_to_jd() */
	static double julianDate(int year, int month, double day);
	static double julianDateOf(qint64 secondsSinceEpoch);
	/* "2026-12-21" */
	static QString dateText(double jd);
	/* "2024-04-21.13116", the day with its fraction */
	static QString dateText(double jd, int decimals);
	/* the elements by keyword as the agent reads them, the dates YYYY-MM-DD.dddddd TT, without an epoch of 0 */
	static QString perihelionText(double q, double e, double i, double node, double peri, double tp, double epoch);
	static QString meanAnomalyText(double a, double e, double i, double node, double peri, double m, double epoch);
};

#endif // __SCHEDULERORBIT_H
