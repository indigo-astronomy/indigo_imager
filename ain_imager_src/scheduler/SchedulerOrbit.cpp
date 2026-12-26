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

QString SchedulerOrbit::dateText(double jd, int decimals) {
	// the day starts at midnight, half a day before the julian day
	double start = std::floor(jd + 0.5) - 0.5;
	double fraction = jd - start;
	QDate date = QDate::fromJulianDay(qint64(start + 0.5));
	// a fraction rounded up to the next day is the next day
	QString day = QString::number(date.day() + fraction, 'f', decimals);
	if (day.toDouble() >= date.day() + 1) {
		date = date.addDays(1);
		day = QString::number(date.day(), 'f', decimals);
	}
	if (date.day() < 10) {
		day.prepend('0');
	}
	return date.toString("yyyy-MM-") + day;
}

static QString element(double value, int decimals) {
	// plain decimals as the agent reads them, no exponent, no trailing zeros
	QString text = QString::number(value, 'f', decimals);
	if (text.contains('.')) {
		while (text.endsWith('0')) text.chop(1);
		if (text.endsWith('.')) text.chop(1);
	}
	return text == "-0" ? "0" : text;
}

QString SchedulerOrbit::perihelionText(double q, double e, double i, double node, double peri, double tp, double epoch) {
	QString text = QString("q %1 e %2 i %3 node %4 peri %5 T %6").arg(element(q, 9), element(e, 9), element(i, 6), element(node, 6), element(peri, 6), dateText(tp, 6));
	if (epoch > 0) {
		text += " epoch " + dateText(epoch, 1);
	}
	return text;
}

QString SchedulerOrbit::meanAnomalyText(double a, double e, double i, double node, double peri, double m, double epoch) {
	return QString("a %1 e %2 i %3 node %4 peri %5 M %6 epoch %7").arg(element(a, 9), element(e, 9), element(i, 6), element(node, 6), element(peri, 6), element(m, 6), dateText(epoch, 1));
}

double SchedulerOrbit::daysFromEpoch(double jd) const {
	return epoch > 0 ? jd - epoch : 0;
}

QString SchedulerOrbit::epochWarning(double jd) const {
	double days = daysFromEpoch(jd);
	// SCHEDULER_ORBIT_STALE_DAYS of the agent
	if (std::fabs(days) <= 120) {
		return QString();
	}
	return QString(days > 0 ? "Orbital elements are %1 days old, the target may be off position." :
		"Orbital elements are for a date %1 days from now, the target may be off position.").arg(qRound(std::fabs(days)));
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
		return decimal(token, jd) && *jd >= 2000000 && *jd <= 4000000;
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

/* the checks of indigocat_orbit_prepare(), why they fail */
static QString orbit_problem(const SchedulerOrbit& orbit) {
	if (orbit.q <= 0) return "the perihelion distance must be above 0 AU";
	if (orbit.e < 0 || orbit.e >= 100) return QString("e %1 must be 0 to 100").arg(orbit.e);
	if (orbit.i < 0 || orbit.i > 180) return QString("i %1 must be 0 to 180°").arg(orbit.i);
	return QString();
}

/* the line split at blanks, with where each part starts */
struct Tokens {
	QStringList text;
	QList<int> start;
	int size() const { return text.size(); }
	const QString& operator[](int k) const { return text[k]; }
};

static Tokens split(const QString& value) {
	Tokens tokens;
	static const QRegularExpression part("\\S+");
	QRegularExpressionMatchIterator it = part.globalMatch(value);
	while (it.hasNext()) {
		QRegularExpressionMatch match = it.next();
		tokens.text.append(match.captured());
		tokens.start.append(match.capturedStart());
	}
	return tokens;
}

/* the columns of a name in the line, moved as much as the column of the anchor is: a pasted line may have lost its leading blanks */
static QString column_text(const QString& value, const Tokens& tokens, int anchor, int anchor_column, int column, int width) {
	int shift = tokens.start[anchor] - anchor_column;
	return value.mid(column + shift, width).trimmed();
}

/* MPCORB.DAT: designation, H and G (optional), packed epoch, M, peri, node, incl, e, n, a, ..., the name in columns 167-194 */
static bool asteroid(const QString& value, const Tokens& tokens, int anchor, SchedulerOrbit *orbit) {
	static const char *names[] = { "M", "peri", "node", "i", "e", "n", "a" };
	const QString epoch_text = tokens[anchor];
	double values[7], epoch, skipped;
	for (int k = 1; k < anchor; k++) {
		if (!decimal(tokens[k], &skipped)) {
			orbit->error = QString("a line of MPCORB.DAT, but '%1' before the epoch %2 is not a magnitude").arg(tokens[k], epoch_text);
			return false;
		}
	}
	packed_date(tokens[anchor], &epoch);
	int count = qMin(7, tokens.size() - anchor - 1);
	for (int k = 0; k < count; k++) {
		if (!decimal(tokens[anchor + 1 + k], values + k)) {
			orbit->error = QString("a line of MPCORB.DAT with the epoch %1, but %2 '%3' is not a number").arg(epoch_text, names[k], tokens[anchor + 1 + k]);
			return false;
		}
	}
	if (count < 7) {
		orbit->error = QString("a line of MPCORB.DAT with the epoch %1, but only %2 of the 7 elements after it, M peri node i e n a: paste the whole line").arg(epoch_text).arg(count);
		return false;
	}
	double a = values[6], e = values[4];
	if (a <= 0) {
		orbit->error = QString("a line of MPCORB.DAT, but a %1 must be above 0 AU").arg(a);
		return false;
	}
	if (e < 0 || e >= 1) {
		orbit->error = QString("a line of MPCORB.DAT, but e %1 must be 0 to below 1").arg(e);
		return false;
	}
	orbit->designation = tokens[0];
	orbit->q = a * (1 - e);
	orbit->e = e;
	orbit->i = values[3];
	orbit->node = values[2];
	orbit->peri = values[1];
	orbit->a = a;
	orbit->m = values[0];
	orbit->epoch = epoch;
	QString problem = orbit_problem(*orbit);
	if (!problem.isEmpty()) {
		orbit->error = "a line of MPCORB.DAT, but " + problem;
		return false;
	}
	orbit->kind = SchedulerOrbit::Asteroid;
	// the epoch is in columns 21-25
	if (tokens.start[anchor] >= 20) {
		orbit->name = column_text(value, tokens, anchor, 20, 166, 28);
	}
	return true;
}

/* CometEls.txt: designation, perihelion year, month, day.dddd, q, e, peri, node, incl, epoch YYYYMMDD (optional), H, G, name in columns 103-158, reference */
static bool comet(const QString& value, const Tokens& tokens, SchedulerOrbit *orbit) {
	static const char *names[] = { "q", "e", "peri", "node", "i" };
	for (int anchor = 1; anchor + 2 < tokens.size(); anchor++) {
		if (!all_digits(tokens[anchor], 4)) {
			continue;
		}
		int year = tokens[anchor].toInt();
		const QString& month_text = tokens[anchor + 1];
		if (year < 1000 || year > 2999 || month_text.isEmpty() || month_text.size() > 2 || !all_digits(month_text, month_text.size()) || !tokens[anchor + 2].contains('.')) {
			continue;
		}
		QString perihelion = QString("%1 %2 %3").arg(tokens[anchor], month_text, tokens[anchor + 2]);
		int month = month_text.toInt();
		double day, values[5];
		if (month < 1 || month > 12 || !decimal(tokens[anchor + 2], &day) || day < 1 || day >= 32) {
			orbit->error = QString("a line of CometEls.txt, but the perihelion date %1 is not a date, YYYY MM DD.dddd").arg(perihelion);
			return false;
		}
		int count = qMin(5, tokens.size() - anchor - 3);
		for (int k = 0; k < count; k++) {
			if (!decimal(tokens[anchor + 3 + k], values + k)) {
				orbit->error = QString("a line of CometEls.txt with the perihelion %1, but %2 '%3' is not a number").arg(perihelion, names[k], tokens[anchor + 3 + k]);
				return false;
			}
		}
		if (count < 5) {
			orbit->error = QString("a line of CometEls.txt with the perihelion %1, but only %2 of the 5 elements after it, q e peri node i: paste the whole line").arg(perihelion).arg(count);
			return false;
		}
		orbit->designation = QStringList(tokens.text.mid(0, anchor)).join(' ');
		orbit->q = values[0];
		orbit->e = values[1];
		orbit->i = values[4];
		orbit->node = values[3];
		orbit->peri = values[2];
		orbit->tp = SchedulerOrbit::julianDate(year, month, day);
		orbit->epoch = 0;
		if (anchor + 8 < tokens.size() && all_digits(tokens[anchor + 8], 8)) {
			int date = tokens[anchor + 8].toInt();
			int epoch_month = date / 100 % 100, epoch_day = date % 100;
			if (epoch_month < 1 || epoch_month > 12 || epoch_day < 1 || epoch_day > 31) {
				orbit->error = QString("a line of CometEls.txt, but the epoch %1 is not a date, YYYYMMDD").arg(tokens[anchor + 8]);
				return false;
			}
			orbit->epoch = SchedulerOrbit::julianDate(date / 10000, epoch_month, epoch_day);
		}
		QString problem = orbit_problem(*orbit);
		if (!problem.isEmpty()) {
			orbit->error = "a line of CometEls.txt, but " + problem;
			return false;
		}
		orbit->kind = SchedulerOrbit::Comet;
		// the perihelion year is in columns 15-18
		if (tokens.start[anchor] >= 14) {
			orbit->name = column_text(value, tokens, anchor, 14, 102, 56);
		}
		return true;
	}
	return false;
}

static const QStringList element_names = { "q", "a", "e", "i", "node", "peri", "T", "M", "epoch" };

static bool mpc_line(const QString& value, const Tokens& tokens, SchedulerOrbit *orbit) {
	// the packed epoch of MPCORB.DAT follows the designation and the optional H and G; a comet line has none there
	for (int anchor = 1; anchor <= 3 && anchor < tokens.size(); anchor++) {
		double epoch;
		if (packed_date(tokens[anchor], &epoch)) {
			return asteroid(value, tokens, anchor, orbit);
		}
	}
	if (comet(value, tokens, orbit)) {
		return true;
	}
	if (orbit->error.isEmpty()) {
		if (element_names.contains(tokens[0], Qt::CaseInsensitive)) {
			orbit->error = QString("the elements by keyword start with q, the perihelion form 'q e i node peri T [epoch]', or with a, the mean anomaly form 'a e i node peri M epoch', not with %1").arg(tokens[0]);
		} else if (tokens.size() < 8) {
			orbit->error = "too short for a line of MPCORB.DAT or CometEls.txt: paste the whole line, or give the elements by keyword starting with q or a";
		} else {
			orbit->error = "not a line of MPCORB.DAT, it has no packed epoch like K2555 after the designation, nor of CometEls.txt, it has no perihelion date like 2024 04 21.2225";
		}
	}
	return false;
}

static bool keywords(const Tokens& tokens, bool perihelion, SchedulerOrbit *orbit) {
	enum { Q, A, E, I, NODE, PERI, T, M, EPOCH, KEYS };
	double values[KEYS] = { 0 };
	bool seen[KEYS] = { false };
	for (int k = 0; k < tokens.size(); k += 2) {
		int key = -1;
		for (int n = 0; n < KEYS && key < 0; n++) {
			if (tokens[k].compare(element_names[n], Qt::CaseInsensitive) == 0) key = n;
		}
		if (key < 0) {
			orbit->error = QString("'%1' is not an element, they are q a e i node peri T M epoch").arg(tokens[k]);
			return false;
		}
		if (seen[key]) {
			orbit->error = QString("%1 is given twice").arg(element_names[key]);
			return false;
		}
		if (k + 1 >= tokens.size()) {
			orbit->error = QString("%1 has no value").arg(element_names[key]);
			return false;
		}
		seen[key] = true;
		const QString& text = tokens[k + 1];
		double *value = values + key;
		bool number = decimal(text, value);
		QString problem;
		switch (key) {
			case T:
			case EPOCH:
				if (!orbit_date(text, value)) problem = QString("%1 '%2' is not a date, YYYY-MM-DD.ddd TT or a julian date").arg(element_names[key], text);
				break;
			case Q:
			case A:
				if (!number || *value < 0 || *value > 1000000) problem = QString("%1 '%2' must be a distance in AU").arg(element_names[key], text);
				break;
			case E:
				if (!number || *value < 0 || *value > 100) problem = QString("e '%1' must be 0 to 100").arg(text);
				break;
			case I:
				if (!number || *value < 0 || *value > 180) problem = QString("i '%1' must be 0 to 180°").arg(text);
				break;
			default:
				if (!number || *value < -360 || *value > 360) problem = QString("%1 '%2' must be -360 to 360°").arg(element_names[key], text);
				break;
		}
		if (!problem.isEmpty()) {
			if (!number && key != T && key != EPOCH && text.contains(QRegularExpression("[eE]"))) {
				problem += ", a plain decimal number without an exponent";
			}
			orbit->error = problem;
			return false;
		}
	}
	// the elements of the form, the other form's ones are not taken
	QList<int> required = perihelion ? QList<int>({ Q, E, I, NODE, PERI, T }) : QList<int>({ A, E, I, NODE, PERI, M, EPOCH });
	QList<int> other = perihelion ? QList<int>({ A, M }) : QList<int>({ Q, T });
	QString form = perihelion ? "the perihelion form 'q e i node peri T [epoch]'" : "the mean anomaly form 'a e i node peri M epoch'";
	for (int key : other) {
		if (seen[key]) {
			orbit->error = QString("%1 is not an element of %2").arg(element_names[key], form);
			return false;
		}
	}
	QStringList missing;
	for (int key : required) {
		if (!seen[key]) missing.append(element_names[key]);
	}
	if (!missing.isEmpty()) {
		orbit->error = QString("%1 %2 missing, %3").arg(missing.join(missing.size() == 2 ? " and " : ", "), missing.size() == 1 ? "is" : "are", form);
		return false;
	}
	orbit->e = values[E];
	orbit->i = values[I];
	orbit->node = values[NODE];
	orbit->peri = values[PERI];
	orbit->epoch = values[EPOCH];
	if (perihelion) {
		orbit->q = values[Q];
		orbit->tp = values[T];
	} else {
		if (values[A] <= 0) {
			orbit->error = "a must be above 0 AU";
			return false;
		}
		if (values[E] >= 1) {
			orbit->error = QString("e %1 is not an ellipse: the mean anomaly form needs e below 1, give q and T instead").arg(values[E]);
			return false;
		}
		orbit->q = values[A] * (1 - values[E]);
		orbit->a = values[A];
		orbit->m = values[M];
	}
	QString problem = orbit_problem(*orbit);
	if (!problem.isEmpty()) {
		orbit->error = problem;
		return false;
	}
	orbit->kind = perihelion ? SchedulerOrbit::Perihelion : SchedulerOrbit::MeanAnomaly;
	return true;
}

SchedulerOrbit SchedulerOrbit::parse(const QString& value) {
	SchedulerOrbit orbit;
	Tokens tokens = split(value);
	if (tokens.size() == 0) {
		orbit.error = "no elements";
		return orbit;
	}
	QString first = tokens[0];
	bool perihelion = first == "q" || first == "Q";
	bool mean = first == "a" || first == "A";
	bool ok = perihelion || mean ? keywords(tokens, perihelion, &orbit) : mpc_line(value, tokens, &orbit);
	if (!ok) {
		SchedulerOrbit invalid;
		invalid.error = orbit.error;
		return invalid;
	}
	orbit.error.clear();
	return orbit;
}

QString SchedulerOrbit::keywordText() const {
	switch (kind) {
		case Comet:
		case Perihelion:
			return perihelionText(q, e, i, node, peri, tp, epoch);
		case Asteroid:
		case MeanAnomaly:
			return meanAnomalyText(a, e, i, node, peri, m, epoch);
		default:
			return QString();
	}
}

QString SchedulerOrbit::summary() const {
	if (!valid()) {
		return QString();
	}
	QString kind;
	QString object = name.isEmpty() ? designation : name;
	switch (this->kind) {
		case Asteroid: kind = "asteroid " + object; break;
		case Comet: kind = "comet " + object; break;
		case Perihelion: kind = "perihelion form"; break;
		default: kind = "mean anomaly form"; break;
	}
	// four digits are enough to tell what the orbit is, the elements keep all of them
	QString text = QString("%1: q %2 AU, e %3, i %4°").arg(kind).arg(q, 0, 'g', 4).arg(e, 0, 'g', 4).arg(i, 0, 'f', 1);
	if (epoch > 0) {
		text += ", epoch " + dateText(epoch);
	}
	return text;
}
