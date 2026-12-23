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

#include "SchedulerOrbit.h"

#include <QDate>
#include <QRegularExpression>
#include <QStringList>
#include <cmath>

double SchedulerOrbit::julianDate(int year, int month, double day) {
	if (month <= 2) {
		year--;
		month += 12;
	}
	int b = 0;
	if (year > 1582 || (year == 1582 && (month > 10 || (month == 10 && day >= 15)))) {
		int a = (int)std::floor(year / 100.0);
		b = 2 - a + (int)std::floor(a / 4.0);
	}
	return std::floor(365.25 * (year + 4716)) + std::floor(30.6001 * (month + 1)) + day + b - 1524.5;
}

double SchedulerOrbit::julianDateOf(qint64 secondsSinceEpoch) {
	return 2440587.5 + secondsSinceEpoch / 86400.0;
}

QString SchedulerOrbit::dateText(double jd) {
	// the civil date of the julian day, noon to noon is the same date
	return QDate::fromJulianDay(qint64(std::floor(jd + 0.5))).toString("yyyy-MM-dd");
}

double SchedulerOrbit::daysFromEpoch(double jd) const {
	return epoch > 0 ? jd - epoch : 0;
}

/* plain decimal numbers only, no exponent, as the agent reads them */
static bool decimal(const QString& token, double *value) {
	static const QRegularExpression plain("^[0-9+.-]*[0-9][0-9+.-]*$");
	if (!plain.match(token).hasMatch()) {
		return false;
	}
	bool ok;
	*value = token.toDouble(&ok);
	return ok && std::isfinite(*value);
}

static bool number(const QString& token, double min, double max, double *value) {
	return decimal(token, value) && *value >= min && *value <= max;
}

static bool all_digits(const QString& token, int length) {
	if (token.size() != length) {
		return false;
	}
	for (QChar c : token) {
		if (!c.isDigit()) return false;
	}
	return true;
}

/* "YYYY-MM-DD.ddd" in TT or a julian date of at least 2000000 */
static bool orbit_date(const QString& token, double *jd) {
	if (!token.contains('-')) {
		return number(token, 2000000, 4000000, jd);
	}
	static const QRegularExpression date("^(\\d+)-(\\d+)-([0-9.]+)$");
	QRegularExpressionMatch match = date.match(token);
	double day;
	if (!match.hasMatch() || !decimal(match.captured(3), &day)) {
		return false;
	}
	int year = match.captured(1).toInt(), month = match.captured(2).toInt();
	if (year < 1000 || year > 2999 || month < 1 || month > 12 || day < 1 || day >= 32) {
		return false;
	}
	*jd = SchedulerOrbit::julianDate(year, month, day);
	return true;
}

/* the packed date of MPCORB.DAT, K2669 = 2026-06-09: century I-L, two digits, month 1-9 A-C, day 1-9 A-V */
static bool packed_date(const QString& token, double *jd) {
	if (token.size() != 5 || token[0] < 'I' || token[0] > 'L' || !token[1].isDigit() || !token[2].isDigit()) {
		return false;
	}
	char m = token[3].toLatin1(), d = token[4].toLatin1();
	int month, day;
	if (m >= '1' && m <= '9') month = m - '0';
	else if (m >= 'A' && m <= 'C') month = m - 'A' + 10;
	else return false;
	if (d >= '1' && d <= '9') day = d - '0';
	else if (d >= 'A' && d <= 'V') day = d - 'A' + 10;
	else return false;
	int year = (token[0].toLatin1() - 'I' + 18) * 100 + token.mid(1, 2).toInt();
	*jd = SchedulerOrbit::julianDate(year, month, day);
	return true;
}

/* the checks of indigocat_orbit_prepare() */
static bool describes_orbit(const SchedulerOrbit& orbit) {
	return orbit.q > 0 && orbit.e >= 0 && orbit.e < 100 && orbit.i >= 0 && orbit.i <= 180;
}

/* MPCORB.DAT: designation, H and G (optional), packed epoch, M, peri, node, incl, e, n, a, ... */
static bool asteroid(const QStringList& tokens, int anchor, SchedulerOrbit *orbit) {
	double values[7], epoch, skipped;
	if (anchor + 7 >= tokens.size()) {
		return false;
	}
	for (int k = 1; k < anchor; k++) {
		if (!decimal(tokens[k], &skipped)) return false;
	}
	if (!packed_date(tokens[anchor], &epoch)) {
		return false;
	}
	for (int k = 0; k < 7; k++) {
		if (!decimal(tokens[anchor + 1 + k], values + k)) return false;
	}
	double a = values[6];
	orbit->e = values[4];
	if (a <= 0 || orbit->e < 0 || orbit->e >= 1) {
		return false;
	}
	orbit->kind = SchedulerOrbit::Asteroid;
	orbit->designation = tokens[0];
	orbit->q = a * (1 - orbit->e);
	orbit->i = values[3];
	orbit->epoch = epoch;
	return describes_orbit(*orbit);
}

/* CometEls.txt: designation, perihelion year, month, day.dddd, q, e, peri, node, incl, epoch YYYYMMDD (optional), H, G, name, reference */
static bool comet(const QStringList& tokens, SchedulerOrbit *orbit) {
	for (int anchor = 1; anchor + 7 < tokens.size(); anchor++) {
		if (!all_digits(tokens[anchor], 4)) {
			continue;
		}
		int year = tokens[anchor].toInt();
		const QString& month_text = tokens[anchor + 1];
		if (year < 1000 || year > 2999 || month_text.isEmpty() || month_text.size() > 2 || !all_digits(month_text, month_text.size()) || !tokens[anchor + 2].contains('.')) {
			continue;
		}
		int month = month_text.toInt();
		double day, values[5];
		if (month < 1 || month > 12 || !decimal(tokens[anchor + 2], &day) || day < 1 || day >= 32) {
			return false;
		}
		for (int k = 0; k < 5; k++) {
			if (!decimal(tokens[anchor + 3 + k], values + k)) return false;
		}
		orbit->kind = SchedulerOrbit::Comet;
		orbit->designation = QStringList(tokens.mid(0, anchor)).join(' ');
		orbit->q = values[0];
		orbit->e = values[1];
		orbit->i = values[4];
		orbit->epoch = 0;
		if (anchor + 8 < tokens.size() && all_digits(tokens[anchor + 8], 8)) {
			int date = tokens[anchor + 8].toInt();
			int epoch_month = date / 100 % 100, epoch_day = date % 100;
			if (epoch_month < 1 || epoch_month > 12 || epoch_day < 1 || epoch_day > 31) {
				return false;
			}
			orbit->epoch = SchedulerOrbit::julianDate(date / 10000, epoch_month, epoch_day);
		}
		return describes_orbit(*orbit);
	}
	return false;
}

static bool mpc_line(const QStringList& tokens, SchedulerOrbit *orbit) {
	if (tokens.size() < 8) {
		return false;
	}
	// the packed epoch of MPCORB.DAT follows the designation and the optional H and G; a comet line has none there
	for (int anchor = 1; anchor <= 3; anchor++) {
		double epoch;
		if (packed_date(tokens[anchor], &epoch)) {
			return asteroid(tokens, anchor, orbit);
		}
	}
	return comet(tokens, orbit);
}

static bool keywords(const QStringList& tokens, bool perihelion, SchedulerOrbit *orbit) {
	static const QStringList names = { "q", "a", "e", "i", "node", "peri", "t", "m", "epoch" };
	enum { Q, A, E, I, NODE, PERI, T, M, EPOCH, KEYS };
	double values[KEYS] = { 0 };
	bool seen[KEYS] = { false };
	if (tokens.size() > 2 * KEYS || tokens.size() % 2) {
		return false;
	}
	for (int k = 0; k < tokens.size(); k += 2) {
		int key = names.indexOf(tokens[k].toLower());
		if (key < 0 || seen[key]) {
			return false;
		}
		seen[key] = true;
		bool ok;
		switch (key) {
			case T:
			case EPOCH:
				ok = orbit_date(tokens[k + 1], values + key);
				break;
			case Q:
			case A:
				ok = number(tokens[k + 1], 0, 1000000, values + key);
				break;
			case E:
				ok = number(tokens[k + 1], 0, 100, values + key);
				break;
			case I:
				ok = number(tokens[k + 1], 0, 180, values + key);
				break;
			default:
				ok = number(tokens[k + 1], -360, 360, values + key);
				break;
		}
		if (!ok) {
			return false;
		}
	}
	if (!seen[E] || !seen[I] || !seen[NODE] || !seen[PERI]) {
		return false;
	}
	orbit->e = values[E];
	orbit->i = values[I];
	orbit->epoch = values[EPOCH];
	if (perihelion) {
		if (!seen[Q] || !seen[T] || seen[A] || seen[M]) {
			return false;
		}
		orbit->kind = SchedulerOrbit::Perihelion;
		orbit->q = values[Q];
	} else {
		if (!seen[A] || !seen[M] || !seen[EPOCH] || seen[Q] || seen[T] || values[A] <= 0 || values[E] >= 1) {
			return false;
		}
		orbit->kind = SchedulerOrbit::MeanAnomaly;
		orbit->q = values[A] * (1 - values[E]);
	}
	return describes_orbit(*orbit);
}

SchedulerOrbit SchedulerOrbit::parse(const QString& value) {
	SchedulerOrbit orbit;
	QStringList tokens = value.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
	if (tokens.isEmpty()) {
		orbit.error = "no orbit";
		return orbit;
	}
	QString first = tokens.first();
	bool perihelion = first == "q" || first == "Q";
	bool mean = first == "a" || first == "A";
	bool ok = perihelion || mean ? keywords(tokens, perihelion, &orbit) : mpc_line(tokens, &orbit);
	if (!ok) {
		SchedulerOrbit invalid;
		if (perihelion) {
			invalid.error = "expected q AU e ecc i deg node deg peri deg T date [epoch date]";
		} else if (mean) {
			invalid.error = "expected a AU e ecc i deg node deg peri deg M deg epoch date, an elliptic orbit";
		} else {
			invalid.error = "not a line of MPCORB.DAT or CometEls.txt";
		}
		return invalid;
	}
	return orbit;
}

QString SchedulerOrbit::summary() const {
	if (!valid()) {
		return QString();
	}
	QString kind;
	switch (this->kind) {
		case Asteroid: kind = "asteroid " + designation; break;
		case Comet: kind = "comet " + designation; break;
		default: kind = "elements"; break;
	}
	QString text = QString("%1: q %2 AU, e %3, i %4°").arg(kind).arg(q, 0, 'g', 6).arg(e, 0, 'g', 6).arg(i, 0, 'f', 1);
	if (epoch > 0) {
		text += ", epoch " + dateText(epoch);
	}
	return text;
}
