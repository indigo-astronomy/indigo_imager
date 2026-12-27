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

#include "SchedulerAltitudeChart.h"
#include "widget_state.h"
#include "SchedulerProperty.h"

#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QToolTip>
#include <cmath>

// MARK: Positions

static const double DEG = M_PI / 180.0;

static double julianDay(qint64 t) {
	return t / 86400.0 + 2440587.5;
}

static double normalize(double degrees) {
	degrees = std::fmod(degrees, 360.0);
	return degrees < 0 ? degrees + 360.0 : degrees;
}

static void eclipticToEquatorial(double longitude, double latitude, double obliquity, double *ra, double *dec) {
	double l = longitude * DEG, b = latitude * DEG, e = obliquity * DEG;
	double x = std::cos(b) * std::cos(l);
	double y = std::cos(e) * std::cos(b) * std::sin(l) - std::sin(e) * std::sin(b);
	double z = std::sin(e) * std::cos(b) * std::sin(l) + std::cos(e) * std::sin(b);
	*ra = normalize(std::atan2(y, x) / DEG) / 15.0;
	*dec = std::asin(z) / DEG;
}

void SchedulerSky::sun(qint64 t, double *ra, double *dec) {
	double n = julianDay(t) - 2451545.0;
	double l = normalize(280.460 + 0.9856474 * n);
	double g = normalize(357.528 + 0.9856003 * n) * DEG;
	double lambda = l + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g);
	eclipticToEquatorial(lambda, 0, 23.439 - 0.0000004 * n, ra, dec);
}

void SchedulerSky::moon(qint64 t, double *ra, double *dec, double *parallax) {
	double n = julianDay(t) - 2451545.0;
	double c = n / 36525.0;
	auto s = [](double degrees) { return std::sin(normalize(degrees) * DEG); };
	auto k = [](double degrees) { return std::cos(normalize(degrees) * DEG); };
	double lambda = 218.32 + 481267.881 * c
		+ 6.29 * s(135.0 + 477198.87 * c) - 1.27 * s(259.3 - 413335.36 * c)
		+ 0.66 * s(235.7 + 890534.22 * c) + 0.21 * s(269.9 + 954397.74 * c)
		- 0.19 * s(357.5 + 35999.05 * c) - 0.11 * s(186.5 + 966404.03 * c);
	double beta = 5.13 * s(93.3 + 483202.02 * c) + 0.28 * s(228.2 + 960400.89 * c)
		- 0.28 * s(318.3 + 6003.15 * c) - 0.17 * s(217.6 - 407332.21 * c);
	*parallax = 0.9508 + 0.0518 * k(134.9 + 477198.85 * c) + 0.0095 * k(259.2 - 413335.38 * c)
		+ 0.0078 * k(235.7 + 890534.23 * c) + 0.0028 * k(269.9 + 954397.70 * c);
	eclipticToEquatorial(lambda, beta, 23.439 - 0.0000004 * n, ra, dec);
}

double SchedulerSky::altitude(double ra, double dec, qint64 t, double latitude, double longitude) {
	double gmst = 280.46061837 + 360.98564736629 * (julianDay(t) - 2451545.0);
	double hour_angle = (gmst + longitude - ra * 15.0) * DEG;
	double phi = latitude * DEG, delta = dec * DEG;
	double sin_altitude = std::sin(phi) * std::sin(delta) + std::cos(phi) * std::cos(delta) * std::cos(hour_angle);
	return std::asin(qBound(-1.0, sin_altitude, 1.0)) / DEG;
}

double SchedulerSky::targetAltitude(double ra, double dec, qint64 t, double latitude, double longitude) {
	double years = (julianDay(t) - 2451545.0) / 365.25;
	double alpha = ra * 15 * DEG, delta = qBound(-89.9, dec, 89.9) * DEG;
	double ra_date = ra + (3.075 + 1.336 * std::sin(alpha) * std::tan(delta)) * years / 3600.0;
	double dec_date = dec + 20.04 * std::cos(alpha) * years / 3600.0;
	return altitude(ra_date, dec_date, t, latitude, longitude);
}

QColor SchedulerSky::markedColor(bool dark) {
	// --scheduler-accent of scheduler.html
	return dark ? QColor(0x8b, 0xb9, 0xfe) : QColor(0x0d, 0x6e, 0xfd);
}

QColor SchedulerSky::moonColor(bool dark) {
	return dark ? QColor(0xa8, 0xd8, 0xf0, 220) : QColor(0x4a, 0x90, 0xc0, 220);
}

QColor SchedulerSky::twilightShade(double sun, bool dark) {
	// --scheduler-sky and the opacities of the shades of scheduler.html
	QColor sky = dark ? QColor(0x6c, 0x9b, 0xe0) : QColor(0x3d, 0x7c, 0xcf);
	double opacity = sun >= 0 ? 0.55 : sun >= -6 ? 0.4 : sun >= -12 ? 0.25 : sun >= -18 ? 0.12 : 0;
	sky.setAlphaF(opacity);
	return sky;
}

double SchedulerSky::sunAltitude(qint64 t, double latitude, double longitude) {
	double ra, dec;
	sun(t, &ra, &dec);
	return altitude(ra, dec, t, latitude, longitude);
}

double SchedulerSky::moonAltitude(qint64 t, double latitude, double longitude) {
	double ra, dec, parallax;
	moon(t, &ra, &dec, &parallax);
	double geocentric = altitude(ra, dec, t, latitude, longitude);
	return geocentric - parallax * std::cos(geocentric * DEG);
}

QPair<qint64, qint64> SchedulerSky::nightWindow(qint64 now, double latitude, double longitude) {
	const qint64 step = 600;
	const qint64 day = 86400;
	auto dark = [&](qint64 t) { return sunAltitude(t, latitude, longitude) < -0.833; };
	auto whole_hours = [](qint64 start, qint64 end) {
		return qMakePair(start - ((start % 3600) + 3600) % 3600, end + (3600 - ((end % 3600) + 3600) % 3600) % 3600);
	};
	qint64 start = now;
	if (dark(now)) {
		while (start > now - day && dark(start - step)) start -= step;
	} else {
		while (start < now + day && !dark(start)) start += step;
	}
	qint64 end = start;
	while (end < start + day && dark(end)) end += step;
	if (start <= now - day || start >= now + day || end >= start + day) {
		// the Sun does not set or does not rise
		return whole_hours(now - 2 * 3600, now + 22 * 3600);
	}
	// the samples find the sunset up to a step late
	return whole_hours(start - 3600 - step, end + 3600);
}

// MARK: Chart

SchedulerAltitudeChart::SchedulerAltitudeChart(QWidget *parent) : QWidget(parent) {
	setObjectName("SchedulerAltitudeChart");
	setMouseTracking(true);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
	m_timer = new QTimer(this);
	m_timer->setInterval(60 * 1000);
	connect(m_timer, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
	m_timer->start();
}

void SchedulerAltitudeChart::setSite(bool known, double latitude, double longitude) {
	if (known == m_site_known && latitude == m_latitude && longitude == m_longitude) return;
	m_site_known = known;
	m_latitude = latitude;
	m_longitude = longitude;
	update();
}

void SchedulerAltitudeChart::setTargets(const QList<Target>& targets) {
	m_targets = targets;
	update();
}

void SchedulerAltitudeChart::setAltitudeLimits(double minimum, double maximum) {
	if (minimum == m_min_altitude && maximum == m_max_altitude) return;
	m_min_altitude = minimum;
	m_max_altitude = maximum;
	update();
}

void SchedulerAltitudeChart::setRuns(const QList<Run>& runs) {
	m_runs = runs;
	update();
}

void SchedulerAltitudeChart::setHistoryRuns(const QList<Run>& runs) {
	m_history_runs = runs;
	update();
}

void SchedulerAltitudeChart::setTaskStates(const QMap<QString, int>& states) {
	if (states == m_task_states) return;
	m_task_states = states;
	update();
}

/* the colors of the states in the task list: busy yellow, ok green, alert red, idle the given one */
static QColor stateColor(int state, const QColor& idle) {
	switch (state) {
		case SCHEDULER_OK: return STATE_OK_TEXT;
		case SCHEDULER_BUSY: return STATE_BUSY_TEXT;
		case SCHEDULER_ALERT: return STATE_ALERT_TEXT;
		default: return idle;
	}
}

static const char *stateName(int state) {
	switch (state) {
		case SCHEDULER_OK: return "ok";
		case SCHEDULER_BUSY: return "busy";
		case SCHEDULER_ALERT: return "alert";
		default: return "idle";
	}
}

void SchedulerAltitudeChart::setHighlighted(const QStringList& names) {
	if (names == m_highlighted) return;
	m_highlighted = names;
	update();
}

void SchedulerAltitudeChart::setNow(qint64 now) {
	m_now = now;
	update();
}

QString SchedulerAltitudeChart::describe() const {
	if (!m_site_known) {
		return "no site";
	}
	QStringList targets, runs, ran, colors;
	for (const Target& target : m_targets) {
		targets << target.name;
		colors << QString("%1:%2").arg(target.name, stateName(m_task_states.value(target.name, SCHEDULER_IDLE)));
	}
	for (const Run& run : m_runs) runs << run.name;
	for (const Run& run : m_history_runs) ran << QString("%1:%2").arg(run.name, stateName(run.state));
	// where each run of the plan, then of the history, is drawn: at its own position, at the target of its
	// task, or only as its bar
	QStringList positions;
	for (const QList<Run> *list : { &m_runs, &m_history_runs }) {
		for (const Run& run : *list) {
			positions << QString("%1:%2").arg(run.name, run.ownTarget ? "run" : run.hasTarget ? "task" : "bar");
		}
	}
	return QString("site %1 %2 | targets %3 | runs %4 | highlighted %5 | ran %6 | colors %7 | limits %8-%9 | positions %10")
		.arg(m_latitude, 0, 'f', 1).arg(m_longitude, 0, 'f', 1)
		.arg(targets.join(",")).arg(runs.join(",")).arg(m_highlighted.join(",")).arg(ran.join(",")).arg(colors.join(","))
		.arg(m_min_altitude, 0, 'f', 0).arg(m_max_altitude, 0, 'f', 0).arg(positions.join(","));
}

bool SchedulerAltitudeChart::hasOwnCurve(const Run& run) const {
	if (!run.hasTarget) return false;
	for (const Target& target : m_targets) {
		if (target.name == run.name) return false;
	}
	return true;
}

qint64 SchedulerAltitudeChart::now() const {
	return m_now ? m_now : QDateTime::currentSecsSinceEpoch();
}

QSize SchedulerAltitudeChart::sizeHint() const {
	return QSize(300, 200);
}

QSize SchedulerAltitudeChart::minimumSizeHint() const {
	return QSize(160, 120);
}

QRect SchedulerAltitudeChart::plotRect() const {
	QFontMetrics metrics(font());
	int left = metrics.horizontalAdvance("90°") + 8;
	int bottom = metrics.height() + 10;
	// on the right the half of an hour label centered on the last hour
	int right = qMax(6, metrics.horizontalAdvance("00") / 2 + 2);
	return QRect(left, metrics.height() / 2 + 2, width() - left - right, height() - bottom - metrics.height() / 2 - 2);
}

void SchedulerAltitudeChart::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	const QPalette& pal = palette();
	QColor text = pal.color(QPalette::WindowText);
	// the marked tasks, their curves, limits and runs, in the accent of the web UI
	QColor highlight = SchedulerSky::markedColor(pal.color(QPalette::Window).lightness() < 128);
	QColor faint = text;
	faint.setAlpha(70);

	QRect r = plotRect();
	p.fillRect(r, pal.color(QPalette::Base));
	if (!m_site_known || r.width() < 20 || r.height() < 20) {
		p.setPen(text);
		p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, "The site is not known:\nthe Mount Agent of the scheduler sets it");
		p.setPen(faint);
		p.drawRect(r);
		return;
	}

	qint64 t_now = now();
	QPair<qint64, qint64> window = SchedulerSky::nightWindow(t_now, m_latitude, m_longitude);
	double span = double(window.second - window.first);
	auto x_of = [&](qint64 t) { return r.left() + (t - window.first) / span * r.width(); };
	auto y_of = [&](double altitude) { return r.bottom() - qBound(0.0, altitude, 90.0) / 90.0 * r.height(); };
	auto t_of = [&](double x) { return window.first + qint64((x - r.left()) / r.width() * span); };

	// the daylight and the twilight in the blue of the web UI: the darker the sky, the less of it
	bool dark = pal.color(QPalette::Window).lightness() < 128;
	for (int x = r.left(); x <= r.right(); x += 2) {
		QColor sky = SchedulerSky::twilightShade(SchedulerSky::sunAltitude(t_of(x + 1), m_latitude, m_longitude), dark);
		if (sky.alpha()) {
			p.fillRect(QRectF(x, r.top(), qMin(2, r.right() - x + 1), r.height()), sky);
		}
	}

	// the altitude grid and the hours
	p.setPen(QPen(faint, 1, Qt::DotLine));
	for (int altitude : { 30, 60 }) {
		p.drawLine(QPointF(r.left(), y_of(altitude)), QPointF(r.right(), y_of(altitude)));
	}
	// the global altitude limits of the agent, no target is scheduled outside them
	QColor limits = text;
	limits.setAlpha(150);
	p.setPen(QPen(limits, 1.2, Qt::DotLine));
	if (m_min_altitude > 0) p.drawLine(QPointF(r.left(), y_of(m_min_altitude)), QPointF(r.right(), y_of(m_min_altitude)));
	if (m_max_altitude < 90) p.drawLine(QPointF(r.left(), y_of(m_max_altitude)), QPointF(r.right(), y_of(m_max_altitude)));
	QFontMetrics metrics(font());
	p.setPen(text);
	for (int altitude : { 0, 30, 60, 90 }) {
		QRectF label(0, y_of(altitude) - metrics.height() / 2.0, r.left() - 4, metrics.height());
		p.drawText(label, Qt::AlignRight | Qt::AlignVCenter, QString("%1°").arg(altitude));
	}
	int hours = int(span / 3600);
	int label_step = 1;
	while (label_step < 6 && r.width() / double(hours) * label_step < metrics.horizontalAdvance("00") * 2.5) label_step++;
	for (qint64 t = window.first; t <= window.second; t += 3600) {
		double x = x_of(t);
		int hour = int((t / 3600) % 24);
		p.setPen(faint);
		p.drawLine(QPointF(x, r.bottom()), QPointF(x, r.bottom() + 3));
		if (hour % label_step == 0) {
			p.setPen(text);
			QString label = QString("%1").arg(hour, 2, 10, QChar('0'));
			QRectF box(x - 20, r.bottom() + 8, 40, metrics.height());
			p.drawText(box, Qt::AlignHCenter | Qt::AlignTop, label);
		}
	}

	// the left and the right edge of a run in whole pixels, for its line and its bar alike: they are aligned and
	// a run ends where the next one starts; a short run is still 2 pixels wide
	auto run_edges = [&](const Run& run) {
		int left = qRound(qMax(double(r.left()), x_of(run.start)));
		int right = qRound(qMin(double(r.left() + r.width()), x_of(qMax(run.end, run.start + 60))));
		return qMakePair(left, qMax(left + 2, right));
	};

	const qint64 sample = 300;
	auto curve = [&](std::function<double(qint64)> altitude_at, qint64 from, qint64 to) {
		QPainterPath path;
		bool drawing = false;
		for (qint64 t = from; t <= to + sample; t += sample) {
			qint64 at = qMin(t, to);
			double altitude = altitude_at(at);
			QPointF point(x_of(at), y_of(altitude));
			if (altitude < 0) {
				if (drawing) path.lineTo(point);
				drawing = false;
			} else if (!drawing) {
				path.moveTo(point);
				drawing = true;
			} else {
				path.lineTo(point);
			}
			if (at == to) break;
		}
		return path;
	};

	p.save();
	p.setClipRect(r.adjusted(0, -1, 0, 1));

	// the Moon dotted in pale blue, apart from the grey targets and the colors of the states
	p.setPen(QPen(SchedulerSky::moonColor(dark), 1.5, Qt::DotLine));
	p.drawPath(curve([&](qint64 t) { return SchedulerSky::moonAltitude(t, m_latitude, m_longitude); }, window.first, window.second));

	// the targets, the running one over the others and the highlighted ones last; a planned or a finished
	// run is the thick part of the curve in the color of its state in the task list or the history, a queued
	// one in the color of the curve; only the selected and the running task are named
	auto running = [this](const Target& target) { return m_task_states.value(target.name, SCHEDULER_IDLE) == SCHEDULER_BUSY; };
	QList<const Target*> order;
	for (const Target& target : m_targets) if (!m_highlighted.contains(target.name) && !running(target)) order.append(&target);
	for (const Target& target : m_targets) if (!m_highlighted.contains(target.name) && running(target)) order.append(&target);
	for (const Target& target : m_targets) if (m_highlighted.contains(target.name)) order.append(&target);
	QColor other = text;
	other.setAlpha(150);
	// a run is drawn where it observes, its own position if it has one, the curve of its task otherwise
	auto run_altitude = [&](const Run& run) -> std::function<double(qint64)> {
		double ra = run.ra, dec = run.dec;
		return [=](qint64 t) { return SchedulerSky::targetAltitude(ra, dec, t, m_latitude, m_longitude); };
	};
	// the thick line of a run: its round ends are inside its edges, not over the runs beside it
	auto draw_run = [&](const Run& run, const std::function<double(qint64)>& altitude_at, const QColor& color, bool marked) {
		QPair<int, int> edges = run_edges(run);
		double width = marked ? 5.0 : 4.0;
		// a run shorter than its round ends is a dot, cut at the edges
		double inset = qMin(width, double(edges.second - edges.first)) / 2;
		qint64 from = t_of(edges.first + inset), to = qMax(from + 1, t_of(edges.second - inset));
		p.save();
		p.setClipRect(QRect(edges.first, r.top() - 1, edges.second - edges.first, r.height() + 2), Qt::IntersectClip);
		p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
		p.drawPath(curve(altitude_at, from, to));
		p.restore();
	};
	// the curves stay as long as the plot, the site and the night do
	QString curves_key = QString("%1 %2 %3 %4 %5 %6 %7 %8").arg(r.left()).arg(r.top()).arg(r.width()).arg(r.height()).arg(m_latitude, 0, 'g', 12).arg(m_longitude, 0, 'g', 12).arg(window.first).arg(window.second);
	// and as long as they are not many more than the targets, after the tasks of the night came and went
	if (curves_key != m_curves_key || m_curves.size() > 2 * m_targets.size() + 64) {
		m_curves.clear();
		m_curves_key = curves_key;
	}
	auto target_curve = [&](const Target& target) -> const Curve& {
		QPair<double, double> position(target.ra, target.dec);
		auto found = m_curves.constFind(position);
		if (found != m_curves.constEnd()) return *found;
		auto altitude_at = [&](qint64 t) { return SchedulerSky::targetAltitude(target.ra, target.dec, t, m_latitude, m_longitude); };
		Curve made;
		made.path = curve(altitude_at, window.first, window.second);
		made.best = window.first;
		for (qint64 t = window.first; t <= window.second; t += sample) {
			double altitude = altitude_at(t);
			if (altitude > made.bestAltitude) {
				made.bestAltitude = altitude;
				made.best = t;
			}
		}
		return *m_curves.insert(position, made);
	};
	for (const Target *target : order) {
		bool marked = m_highlighted.contains(target->name);
		bool busy = running(*target);
		QColor color = marked ? highlight : other;
		// a run has the color of its state: running yellow, done green, failed red
		QColor run_color = stateColor(m_task_states.value(target->name, SCHEDULER_IDLE), color);
		auto altitude_at = [&](qint64 t) { return SchedulerSky::targetAltitude(target->ra, target->dec, t, m_latitude, m_longitude); };
		// the own @altitude of the selected task where it is above the global minimum
		if (marked && target->minAltitude > m_min_altitude) {
			QColor limit = highlight;
			limit.setAlpha(140);
			p.setPen(QPen(limit, 1, Qt::DotLine));
			p.drawLine(QPointF(r.left(), y_of(target->minAltitude)), QPointF(r.right(), y_of(target->minAltitude)));
		}
		const Curve& cached = target_curve(*target);
		p.setPen(QPen(color, marked ? 2.0 : 1.2));
		p.drawPath(cached.path);
		for (const Run& run : m_history_runs) {
			if (run.name != target->name || run.end < window.first || run.start > window.second) continue;
			draw_run(run, run.hasTarget ? run_altitude(run) : std::function<double(qint64)>(altitude_at), stateColor(run.state, color), marked);
		}
		for (const Run& run : m_runs) {
			if (run.name != target->name || run.end < window.first || run.start > window.second) continue;
			draw_run(run, run.hasTarget ? run_altitude(run) : std::function<double(qint64)>(altitude_at), run_color, marked);
		}
		// the name at the highest point
		qint64 best = cached.best;
		double best_altitude = cached.bestAltitude;
		// only the selected and the running task are named
		if (best_altitude > 0 && (marked || busy)) {
			QString name = metrics.elidedText(target->name, Qt::ElideRight, r.width() / 3);
			double width = metrics.horizontalAdvance(name);
			double x = qBound(double(r.left() + 2), x_of(best) - width / 2, r.right() - width - 2);
			double y = qMax(double(r.top() + metrics.ascent() + 1), y_of(best_altitude) - 4);
			p.setPen(color);
			p.drawText(QPointF(x, y), name);
		}
	}

	// the runs of the tasks without a target curve that have a position of their own, like the runs of @orbit
	// at the position of the orbit at each run: only the runs, the running and the selected task last, named
	auto own_curves = [&](bool marked, bool busy) {
		auto draw = [&](const Run& run, const QColor& color) {
			if (!hasOwnCurve(run) || run.end < window.first || run.start > window.second) return;
			if (m_highlighted.contains(run.name) != marked) return;
			if (!marked && (m_task_states.value(run.name, SCHEDULER_IDLE) == SCHEDULER_BUSY) != busy) return;
			qint64 from = qMax(run.start, window.first), to = qMin(run.end, window.second);
			auto altitude_at = run_altitude(run);
			draw_run(run, altitude_at, color, marked);
			if (!marked && !busy) return;
			qint64 best = from;
			double best_altitude = -90;
			for (qint64 t = from; t <= to; t += 60) {
				double altitude = altitude_at(t);
				if (altitude > best_altitude) {
					best_altitude = altitude;
					best = t;
				}
			}
			if (best_altitude <= 0) return;
			QString name = metrics.elidedText(run.name, Qt::ElideRight, r.width() / 3);
			double width = metrics.horizontalAdvance(name);
			double x = qBound(double(r.left() + 2), x_of(best) - width / 2, r.right() - width - 2);
			double y = qMax(double(r.top() + metrics.ascent() + 1), y_of(best_altitude) - 6);
			p.setPen(marked ? highlight : other);
			p.drawText(QPointF(x, y), name);
		};
		QColor color = marked ? highlight : other;
		for (const Run& run : m_history_runs) draw(run, stateColor(run.state, color));
		for (const Run& run : m_runs) draw(run, stateColor(m_task_states.value(run.name, SCHEDULER_IDLE), color));
	};
	own_curves(false, false);
	own_curves(false, true);
	own_curves(true, false);
	p.restore();

	// the finished and the planned runs of all tasks, under the time axis: a finished run in the color
	// of its result, a planned one in the color of its task
	auto bar = [&](const Run& run, const QColor& color) {
		if (run.end < window.first || run.start > window.second) return;
		QPair<int, int> edges = run_edges(run);
		p.fillRect(QRect(edges.first, r.bottom() + 2, edges.second - edges.first, 4), color);
	};
	for (const Run& run : m_history_runs) {
		bar(run, stateColor(run.state, other));
	}
	for (const Run& run : m_runs) {
		bar(run, stateColor(m_task_states.value(run.name, SCHEDULER_IDLE), m_highlighted.contains(run.name) ? highlight : other));
	}

	// now in red, as the present time of a calendar, inside the frame: the frame is drawn centered on the edges
	// of the plot and takes half of the pixels on both sides of them, the line one column of whole pixels between
	if (t_now >= window.first && t_now <= window.second) {
		p.setPen(QPen(NOW_LINE, 1, Qt::SolidLine, Qt::FlatCap));
		double x = std::floor(qBound(r.left() + 1.0, x_of(t_now), r.left() + r.width() - 2.0)) + 0.5;
		p.drawLine(QPointF(x, r.top() + 1), QPointF(x, r.top() + r.height() - 1));
	}
	p.setPen(faint);
	p.setBrush(Qt::NoBrush);
	p.drawRect(r);
}

void SchedulerAltitudeChart::mouseMoveEvent(QMouseEvent *event) {
	showInfo(event->pos(), event->globalPos());
}

/* the hover delay brings a tooltip event, it shows the same text as the mouse moves, not a fixed tooltip
   of this widget or of its parents over it */
bool SchedulerAltitudeChart::event(QEvent *event) {
	if (event->type() == QEvent::ToolTip) {
		QHelpEvent *help = static_cast<QHelpEvent *>(event);
		showInfo(help->pos(), help->globalPos());
		return true;
	}
	return QWidget::event(event);
}

void SchedulerAltitudeChart::showInfo(const QPoint& pos, const QPoint& global) {
	QRect r = plotRect();
	if (!m_site_known || !r.contains(pos)) {
		QToolTip::hideText();
		return;
	}
	QPair<qint64, qint64> window = SchedulerSky::nightWindow(now(), m_latitude, m_longitude);
	qint64 t = window.first + qint64(double(pos.x() - r.left()) / r.width() * (window.second - window.first));
	QStringList lines;
	lines << QDateTime::fromSecsSinceEpoch(t, Qt::UTC).toString("yyyy-MM-dd HH:mm") + " UTC";
	for (const Target& target : m_targets) {
		double altitude = SchedulerSky::targetAltitude(target.ra, target.dec, t, m_latitude, m_longitude);
		if (altitude > 0) lines << QString("%1: %2°").arg(target.name).arg(altitude, 0, 'f', 0);
	}
	// a run of a task without a target curve at its own position, like one of @orbit
	for (const QList<Run> *runs : { &m_history_runs, &m_runs }) {
		for (const Run& run : *runs) {
			if (!hasOwnCurve(run) || t < run.start || t > run.end) continue;
			double altitude = SchedulerSky::targetAltitude(run.ra, run.dec, t, m_latitude, m_longitude);
			lines << QString("%1: %2°").arg(run.name).arg(altitude, 0, 'f', 0);
		}
	}
	double moon = SchedulerSky::moonAltitude(t, m_latitude, m_longitude);
	lines << QString("Moon: %1").arg(moon > 0 ? QString("%1°").arg(moon, 0, 'f', 0) : QString("below the horizon"));
	lines << QString("Sun: %1°").arg(SchedulerSky::sunAltitude(t, m_latitude, m_longitude), 0, 'f', 0);
	for (const Run& run : m_history_runs) {
		if (t >= run.start && t <= run.end) lines << QString("%1: %2").arg(run.state == SCHEDULER_OK ? "Succeeded" : run.state == SCHEDULER_ALERT ? "Failed" : "Ran", run.name);
	}
	for (const Run& run : m_runs) {
		if (t >= run.start && t <= run.end) lines << QString("%1: %2").arg(m_task_states.value(run.name) == SCHEDULER_BUSY ? "Running" : "Planned", run.name);
	}
	QToolTip::showText(global, lines.join("\n"), this);
}
