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

#include "SkyMapView.h"

#include <QPainter>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QUrl>
#include <QDateTime>
#include <QTimer>
#include <QToolButton>
#include <QHBoxLayout>
#include <QMenu>
#include <QAction>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QIcon>
#include <QPixmap>
#include <QFontMetricsF>
#include <algorithm>
#include <cmath>

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double DEG = PI / 180.0;

/* Points further than this from the center (cosine of the angle, ~150°)
   are not drawn - the projection runs away to infinity at the antipode. */
constexpr double CLIP_COS = -0.85;

constexpr double MIN_ZOOM = 0.5;
/* deep enough for the frame of a long focal length to fill the view */
constexpr double MAX_ZOOM = 512;
constexpr double ZOOM_STEP = 1.5;
constexpr double PICK_RADIUS = 12;      /* pixels */
constexpr int GROUND_STEP = 4;          /* pixels per sample of the ground */
constexpr int REFRESH_INTERVAL = 5000;  /* ms - the sky turns 1.25' meanwhile */
constexpr double SEGMENT_STEP = 2;      /* degrees, great circles are drawn in steps of it */
constexpr double FRAME_FILL = 0.55;     /* part of the view the frame takes after zoomToFrame() */
constexpr double INSIDE_OUTLINE = 4;    /* pixels - the distance of a click inside an outline */

const QColor BACKGROUND_COLOR(8, 12, 24);
const QColor GRID_COLOR(45, 65, 105, 130);
const QColor EQUATOR_COLOR(70, 95, 145, 170);
const QColor CONSTELLATION_LINE_COLOR(70, 100, 150, 160);
const QColor CONSTELLATION_NAME_COLOR(95, 125, 180, 180);
const QColor STAR_COLOR(255, 250, 235);
const QColor STAR_LABEL_COLOR(205, 205, 180);
const QColor DEEP_SKY_COLOR(110, 195, 150);
const QColor PLANET_COLOR(255, 195, 110);
const QColor SUN_COLOR(255, 225, 110);
const QColor MOON_COLOR(225, 225, 215);
const QColor GROUND_COLOR(34, 29, 20, 210);
const QColor HORIZON_COLOR(175, 145, 95);
const QColor TELESCOPE_COLOR(255, 70, 70);
const QColor SLEWING_COLOR(255, 170, 40);
const QColor TARGET_COLOR(90, 170, 255);
const QColor SELECTION_COLOR(110, 230, 110);
const QColor INFO_BACKGROUND_COLOR(16, 20, 32, 210);
const QColor INFO_TEXT_COLOR(220, 220, 220);
const QColor INFO_DIM_COLOR(150, 155, 165);
const QColor WARNING_COLOR(255, 110, 90);

const QChar DEGREE_SIGN(0x00B0);
const QChar MINUTE_SIGN(0x2032);
const QChar SECOND_SIGN(0x2033);
const QChar ALPHA_SIGN(0x03B1);
const QChar DELTA_SIGN(0x03B4);
const QChar ELLIPSIS_SIGN(0x2026);

const char *FILE_NAMES[] = {
	"stars.json",
	"dsos.json",
	"constellations.lines.json",
	"constellations.json"
};

/* Deep sky objects of unknown magnitude are taken for faint ones. */
double deep_sky_magnitude(double mag) {
	return mag < 90 ? mag : 12;
}

double normalize_ra(double ra) {
	ra = std::fmod(ra, 24.0);
	if (ra < 0) {
		ra += 24.0;
	}
	return ra;
}

/* The GeoJSON of the server has the right ascension as a longitude in
   degrees, -180 to 180. */
bool json_point(const QJsonArray &coordinates, double &ra, double &dec) {
	if (coordinates.size() < 2) {
		return false;
	}
	ra = normalize_ra(coordinates.at(0).toDouble() / 15.0);
	dec = coordinates.at(1).toDouble();
	return true;
}

bool json_point(const QJsonObject &geometry, double &ra, double &dec) {
	if (geometry.value("type").toString() != "Point") {
		return false;
	}
	return json_point(geometry.value("coordinates").toArray(), ra, dec);
}

/* "M45,  Seven Sisters, The Pleiades" -> "M45, Seven Sisters, The Pleiades" */
QString simplify_names(const QString &names) {
	QStringList parts;
	for (const QString &part : names.split(',')) {
		const QString name = part.simplified();
		if (!name.isEmpty()) {
			parts.append(name);
		}
	}
	return parts.join(", ");
}

/* Label and name the way the server's catalog does: the label is the first
   of the names, the name all of them and the designation. */
void name_deep_sky_object(const QString &id, const QString &names, QString &label, QString &name) {
	label = names.section(',', 0, 0).trimmed();
	if (label.isEmpty()) {
		label = id;
	}
	if (names.isEmpty()) {
		name = id;
	} else if (id.isEmpty() || names.split(", ").contains(id)) {
		name = names;
	} else {
		name = QString("%1 (%2)").arg(names, id);
	}
}

void sort_deep_sky_objects(QVector<SkyMapView::SkyObject> &objects) {
	/* bright first - the labels are drawn in this order */
	std::stable_sort(objects.begin(), objects.end(), [](const SkyMapView::SkyObject &a, const SkyMapView::SkyObject &b) {
		return deep_sky_magnitude(a.mag) < deep_sky_magnitude(b.mag);
	});
}

void to_vector(double ra, double dec, double vector[3]) {
	const double r = ra * 15 * DEG, d = dec * DEG;
	vector[0] = std::cos(d) * std::cos(r);
	vector[1] = std::cos(d) * std::sin(r);
	vector[2] = std::sin(d);
}

QPointF from_vector(const double vector[3]) {
	const double dec = std::atan2(vector[2], std::hypot(vector[0], vector[1])) / DEG;
	const double ra = normalize_ra(std::atan2(vector[1], vector[0]) / DEG / 15);
	return QPointF(ra, dec);
}

/* Append the great circle arc from (ra1, dec1) to (ra2, dec2), without its
   first point, in steps of at most SEGMENT_STEP degrees. Points are
   (ra, dec). */
void append_arc(QVector<QPointF> &points, double ra1, double dec1, double ra2, double dec2) {
	double a[3], b[3];
	to_vector(ra1, dec1, a);
	to_vector(ra2, dec2, b);
	const double cos_angle = std::max(-1.0, std::min(1.0, a[0] * b[0] + a[1] * b[1] + a[2] * b[2]));
	const double angle = std::acos(cos_angle);
	if (angle < 1e-9 || angle > PI - 1e-6) {
		points.append(QPointF(normalize_ra(ra2), dec2));
		return;
	}
	const int steps = std::max(1, (int)std::ceil(angle / DEG / SEGMENT_STEP));
	const double sin_angle = std::sin(angle);
	for (int i = 1; i <= steps; i++) {
		const double t = (double)i / steps;
		const double wa = std::sin((1 - t) * angle) / sin_angle;
		const double wb = std::sin(t * angle) / sin_angle;
		const double v[3] = { wa * a[0] + wb * b[0], wa * a[1] + wb * b[1], wa * a[2] + wb * b[2] };
		points.append(from_vector(v));
	}
}

struct InfoLine {
	QString text;
	QColor color;
	bool bold;
};

/* A rounded box of text lines placed at a corner (or the center) of area. */
void paint_info_box(QPainter &painter, const QRectF &area, const QVector<InfoLine> &lines, Qt::Alignment alignment, const QFont &base_font) {
	if (lines.isEmpty()) {
		return;
	}
	const double margin = 8, padding = 6;
	QFont bold_font = base_font;
	bold_font.setBold(true);
	const QFontMetricsF metrics(base_font), bold_metrics(bold_font);
	const double max_width = std::max(40.0, area.width() - 2 * margin - 2 * padding);
	double width = 0;
	for (const InfoLine &line : lines) {
		width = std::max(width, (line.bold ? bold_metrics : metrics).horizontalAdvance(line.text));
	}
	width = std::min(width, max_width);
	const double line_height = std::max(metrics.height(), bold_metrics.height());
	const QSizeF size(width + 2 * padding, lines.size() * line_height + 2 * padding);
	QPointF corner;
	if (alignment & Qt::AlignRight) {
		corner.setX(area.right() - margin - size.width());
	} else if (alignment & Qt::AlignHCenter) {
		corner.setX(area.center().x() - size.width() / 2);
	} else {
		corner.setX(area.left() + margin);
	}
	if (alignment & Qt::AlignBottom) {
		corner.setY(area.bottom() - margin - size.height());
	} else if (alignment & Qt::AlignVCenter) {
		corner.setY(area.center().y() - size.height() / 2);
	} else {
		corner.setY(area.top() + margin);
	}
	painter.save();
	painter.setPen(Qt::NoPen);
	painter.setBrush(INFO_BACKGROUND_COLOR);
	painter.drawRoundedRect(QRectF(corner, size), 4, 4);
	double y = corner.y() + padding;
	for (const InfoLine &line : lines) {
		const QFontMetricsF &line_metrics = line.bold ? bold_metrics : metrics;
		painter.setFont(line.bold ? bold_font : base_font);
		painter.setPen(line.color);
		const QString text = line_metrics.elidedText(line.text, Qt::ElideRight, width);
		painter.drawText(QPointF(corner.x() + padding, y + line_metrics.ascent()), text);
		y += line_height;
	}
	painter.restore();
}

}  // namespace

SkyMapView::SkyMapView(QWidget *parent) : QWidget(parent) {
	setMouseTracking(true);
	setFocusPolicy(Qt::ClickFocus);
	setCursor(Qt::CrossCursor);
	setAttribute(Qt::WA_OpaquePaintEvent);

	m_network = new QNetworkAccessManager(this);

	/* The sky turns - the horizon and, while the view follows the zenith,
	   the stars move even if nothing else does. */
	m_timer = new QTimer(this);
	m_timer->setInterval(REFRESH_INTERVAL);
	connect(m_timer, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));

	m_toolbar = new QWidget(this);
	m_toolbar->setObjectName("SkyMapToolbar");
	m_toolbar->setAttribute(Qt::WA_StyledBackground, true);
	m_toolbar->setStyleSheet("#SkyMapToolbar { background-color: rgba(16, 20, 32, 210); border-radius: 4px; }");
	QHBoxLayout *layout = new QHBoxLayout(m_toolbar);
	layout->setContentsMargins(3, 3, 3, 3);
	layout->setSpacing(2);

	auto add_button = [&](const QString &icon, const QString &text, const QString &tooltip, bool checkable) {
		QToolButton *button = new QToolButton(m_toolbar);
		QPixmap pixmap(icon);
		if (icon.isEmpty() || pixmap.isNull()) {
			button->setText(text);
		} else {
			button->setIcon(QIcon(pixmap));
		}
		button->setToolTip(tooltip);
		button->setCheckable(checkable);
		button->setFocusPolicy(Qt::NoFocus);
		layout->addWidget(button);
		return button;
	};
	m_zoom_in_button = add_button(":resource/zoom-in.png", "+", "Zoom in", false);
	m_zoom_out_button = add_button(":resource/zoom-out.png", "-", "Zoom out", false);
	m_fit_button = add_button("", "Fit", "Show the whole sky above the horizon", false);
	m_zenith_button = add_button("", "Zenith", "Keep the zenith in the center", true);
	m_telescope_button = add_button("", "Telescope", "Keep the telescope in the center", true);
	m_reload_button = add_button(":resource/reload.png", "Reload", "Load the sky map from the INDIGO server again", false);

	connect(m_zoom_in_button, &QToolButton::clicked, this, &SkyMapView::zoomIn);
	connect(m_zoom_out_button, &QToolButton::clicked, this, &SkyMapView::zoomOut);
	connect(m_fit_button, &QToolButton::clicked, this, &SkyMapView::zoomFit);
	connect(m_zenith_button, &QToolButton::clicked, this, [this](bool checked) {
		if (checked) {
			centerOnZenith();
		} else {
			setFollow(FollowNone);
		}
	});
	connect(m_telescope_button, &QToolButton::clicked, this, [this](bool checked) {
		if (checked) {
			centerOnTelescope();
		} else {
			setFollow(FollowNone);
		}
	});
	connect(m_reload_button, &QToolButton::clicked, this, &SkyMapView::reload);

	m_toolbar->adjustSize();
	m_toolbar->move(8, 8);
	updateToolbar();
	setStatus("Not connected to an INDIGO server");
}

QSize SkyMapView::sizeHint() const {
	return QSize(400, 400);
}

QSize SkyMapView::minimumSizeHint() const {
	return QSize(160, 160);
}

// ----------------------------------------------------------------------
// Loading
// ----------------------------------------------------------------------

void SkyMapView::setServerUrl(const QString &url) {
	if (url == m_server_url) {
		/* the same server - try again only if it failed before */
		if (m_pending == 0 && (m_failed || !isLoaded()) && !m_server_url.isEmpty()) {
			reload();
		}
		return;
	}
	m_server_url = url;
	m_stars.clear();
	if (!m_deep_sky_catalog) {
		m_deep_sky.clear();
	}
	m_solar_system.clear();
	m_constellation_lines.clear();
	m_constellation_names.clear();
	reload();
}

void SkyMapView::reload() {
	m_generation++;
	m_pending = 0;
	m_failed = false;
	m_error.clear();
	updateToolbar();
	if (m_server_url.isEmpty()) {
		setStatus("Not connected to an INDIGO server");
		update();
		return;
	}
	setStatus(QString("Loading the sky map from %1").arg(QUrl(m_server_url).authority()) + ELLIPSIS_SIGN);
	for (int file = 0; file < FileCount; file++) {
		if (file != FileDeepSky || !m_deep_sky_catalog) {
			requestFile((DataFile)file);
		}
	}
	update();
}

void SkyMapView::requestFile(DataFile file) {
	QNetworkRequest request(QUrl(m_server_url + "/data/" + FILE_NAMES[file]));
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
	request.setTransferTimeout(20000);
#endif
	/* The server sends the data gzip compressed, the access manager inflates
	   it as it asks for the encoding itself. */
	QNetworkReply *reply = m_network->get(request);
	m_pending++;
	const int generation = m_generation;
	connect(reply, &QNetworkReply::finished, this, [this, reply, file, generation]() {
		reply->deleteLater();
		if (generation != m_generation) {
			return;  /* a reply to an earlier load */
		}
		m_pending--;
		if (reply->error() != QNetworkReply::NoError) {
			m_failed = true;
			m_error = reply->errorString();
		} else {
			QJsonParseError error;
			const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &error);
			if (error.error != QJsonParseError::NoError || !document.isObject()) {
				m_failed = true;
				m_error = QString("%1: %2").arg(FILE_NAMES[file], error.errorString());
			} else {
				parseFile(file, document.object());
			}
		}
		if (m_pending == 0) {
			const QString server = QUrl(m_server_url).authority();
			if (!isLoaded()) {
				setStatus(QString("The sky map is not available from %1 (%2). The INDIGO server must have web applications enabled.").arg(server, m_error));
			} else if (m_failed) {
				setStatus(QString("The sky map from %1 is incomplete (%2)").arg(server, m_error));
			} else {
				setStatus(QString("Sky map from %1: %2 stars, %3 deep sky objects").arg(server).arg(m_stars.size()).arg(m_deep_sky.size()));
			}
		}
		update();
	});
}

void SkyMapView::parseFile(DataFile file, const QJsonObject &root) {
	const QJsonArray features = root.value("features").toArray();
	switch (file) {
		case FileStars: {
			m_stars.clear();
			m_solar_system.clear();
			m_stars.reserve(features.size());
			for (const QJsonValue &value : features) {
				const QJsonObject feature = value.toObject();
				SkyObject object;
				if (!json_point(feature.value("geometry").toObject(), object.ra, object.dec)) {
					continue;
				}
				const QJsonObject properties = feature.value("properties").toObject();
				const int id = feature.value("id").toInt();
				const QString name = properties.value("name").toString().simplified();
				const QString desig = properties.value("desig").toString().simplified();
				object.mag = properties.value("mag").toDouble(99);
				if (id < 0) {
					/* the solar system bodies have negative ids */
					object.type = ObjectSolarSystem;
					object.label = name;
					object.name = name;
					m_solar_system.append(object);
				} else {
					object.type = ObjectStar;
					object.label = name;
					QStringList names;
					if (!name.isEmpty()) {
						names.append(name);
					}
					if (!desig.isEmpty()) {
						names.append(desig);
					}
					if (id > 0) {
						names.append(QString("HIP %1").arg(id));
					}
					object.name = names.join(", ");
					m_stars.append(object);
				}
			}
			/* faint first, so that the bright ones are drawn over them */
			std::sort(m_stars.begin(), m_stars.end(), [](const SkyObject &a, const SkyObject &b) {
				return a.mag > b.mag;
			});
			break;
		}
		case FileDeepSky: {
			if (m_deep_sky_catalog) {
				break;  /* the catalog set by the application has the sizes */
			}
			m_deep_sky.clear();
			m_deep_sky.reserve(features.size());
			for (const QJsonValue &value : features) {
				const QJsonObject feature = value.toObject();
				SkyObject object;
				if (!json_point(feature.value("geometry").toObject(), object.ra, object.dec)) {
					continue;
				}
				const QJsonObject properties = feature.value("properties").toObject();
				const QString id = feature.value("id").toString().simplified();
				const QString names = simplify_names(properties.value("desig").toString());
				object.type = ObjectDeepSky;
				object.mag = properties.value("mag").toDouble(99);
				if (object.mag == 0) {
					object.mag = 99;  /* the catalog has 0 for an unknown magnitude */
				}
				name_deep_sky_object(id, names, object.label, object.name);
				m_deep_sky.append(object);
			}
			sort_deep_sky_objects(m_deep_sky);
			break;
		}
		case FileConstellationLines: {
			m_constellation_lines.clear();
			for (const QJsonValue &value : features) {
				const QJsonObject geometry = value.toObject().value("geometry").toObject();
				const QString type = geometry.value("type").toString();
				QJsonArray lines;
				if (type == "MultiLineString") {
					lines = geometry.value("coordinates").toArray();
				} else if (type == "LineString") {
					lines.append(geometry.value("coordinates"));
				}
				for (const QJsonValue &line_value : lines) {
					const QJsonArray line = line_value.toArray();
					QVector<QPointF> points;
					double previous_ra = 0, previous_dec = 0;
					for (const QJsonValue &point_value : line) {
						double ra, dec;
						if (!json_point(point_value.toArray(), ra, dec)) {
							continue;
						}
						/* the lines are great circle arcs, keep them curved */
						if (points.isEmpty()) {
							points.append(QPointF(ra, dec));
						} else {
							append_arc(points, previous_ra, previous_dec, ra, dec);
						}
						previous_ra = ra;
						previous_dec = dec;
					}
					if (points.size() > 1) {
						m_constellation_lines.append(points);
					}
				}
			}
			break;
		}
		case FileConstellationNames: {
			m_constellation_names.clear();
			for (const QJsonValue &value : features) {
				const QJsonObject feature = value.toObject();
				ConstellationName constellation;
				if (!json_point(feature.value("geometry").toObject(), constellation.ra, constellation.dec)) {
					continue;
				}
				const QJsonObject properties = feature.value("properties").toObject();
				constellation.name = properties.value("name").toString();
				const QJsonValue rank = properties.value("rank");
				constellation.rank = rank.isString() ? rank.toString().toInt() : rank.toInt(1);
				if (!constellation.name.isEmpty()) {
					m_constellation_names.append(constellation);
				}
			}
			break;
		}
		default:
			break;
	}
}

SkyMapView::SkyObject SkyMapView::deepSkyObject(const QString &id, const QString &names, const QString &kind, double ra, double dec, double mag, double major, double minor, double angle) {
	SkyObject object;
	object.type = ObjectDeepSky;
	object.ra = normalize_ra(ra);
	object.dec = dec;
	object.mag = (mag == 0 || mag > 90) ? 99 : mag;
	object.kind = kind;
	object.major = std::max(0.0, major);
	object.minor = std::max(0.0, minor);
	object.angle = angle;
	name_deep_sky_object(id.simplified(), simplify_names(names), object.label, object.name);
	return object;
}

void SkyMapView::setDeepSkyCatalog(const QVector<SkyObject> &objects) {
	m_deep_sky = objects;
	sort_deep_sky_objects(m_deep_sky);
	const bool had_catalog = m_deep_sky_catalog;
	m_deep_sky_catalog = !m_deep_sky.isEmpty();
	if (had_catalog && !m_deep_sky_catalog && !m_server_url.isEmpty()) {
		reload();  /* back to the server's catalog */
	}
	update();
}

void SkyMapView::setStatus(const QString &status) {
	if (status == m_status) {
		return;
	}
	m_status = status;
	emit statusChanged(m_status);
}

// ----------------------------------------------------------------------
// Telescope and site
// ----------------------------------------------------------------------

void SkyMapView::setTelescopeCoordinates(double ra, double dec, double target_ra, double target_dec, bool slewing) {
	const bool had_telescope = m_has_telescope;
	m_has_telescope = true;
	m_telescope_ra = normalize_ra(ra);
	m_telescope_dec = dec;
	m_target_ra = normalize_ra(target_ra);
	m_target_dec = target_dec;
	m_slewing = slewing;
	if (!had_telescope) {
		updateToolbar();
	}
	update();
}

void SkyMapView::clearTelescope() {
	if (!m_has_telescope) {
		return;
	}
	m_has_telescope = false;
	m_slewing = false;
	if (m_follow == FollowTelescope) {
		setFollow(FollowNone);
	}
	updateToolbar();
	update();
}

void SkyMapView::setLocation(double latitude, double longitude) {
	if (m_has_location && latitude == m_latitude && longitude == m_longitude) {
		return;
	}
	m_has_location = true;
	m_latitude = latitude;
	m_longitude = longitude;
	updateToolbar();
	update();
}

void SkyMapView::clearLocation() {
	if (!m_has_location) {
		return;
	}
	if (m_follow == FollowZenith) {
		/* keep looking where it looked */
		updateProjection();
		m_follow = FollowNone;
	}
	m_has_location = false;
	updateToolbar();
	update();
}

// ----------------------------------------------------------------------
// Camera frame
// ----------------------------------------------------------------------

void SkyMapView::setCameraFrame(double width, double height) {
	if (width <= 0 || height <= 0) {
		clearCameraFrame();
		return;
	}
	if (m_has_frame && width == m_frame_width && height == m_frame_height) {
		return;
	}
	m_has_frame = true;
	m_frame_width = width;
	m_frame_height = height;
	update();
}

void SkyMapView::clearCameraFrame() {
	if (!m_has_frame) {
		return;
	}
	m_has_frame = false;
	update();
}

void SkyMapView::setCameraFrameAngle(double angle) {
	angle = std::fmod(angle, 360.0);
	if (angle < 0) {
		angle += 360;
	}
	if (angle == m_frame_angle) {
		return;
	}
	m_frame_angle = angle;
	update();
}

void SkyMapView::zoomToFrame(double ra, double dec) {
	if (!m_has_frame) {
		centerOn(ra, dec);
		return;
	}
	/* near the center the projection takes m_scale pixels for a radian */
	const double size = std::max(m_frame_width, m_frame_height) * DEG;
	const double view = std::min(width(), height()) * FRAME_FILL;
	setFollow(FollowNone);
	setCenter(ra, dec);
	setZoom(view / size / fitScale());
}

// ----------------------------------------------------------------------
// View
// ----------------------------------------------------------------------

void SkyMapView::setHiddenLayers(int layers) {
	m_hidden_layers = layers;
	update();
}

void SkyMapView::setCenter(double ra, double dec) {
	m_center_ra = normalize_ra(ra);
	m_center_dec = std::max(-90.0, std::min(90.0, dec));
	m_sin_center_dec = std::sin(m_center_dec * DEG);
	m_cos_center_dec = std::cos(m_center_dec * DEG);
}

void SkyMapView::setFollow(Follow follow) {
	m_follow = follow;
	updateToolbar();
	update();
}

void SkyMapView::setZoom(double zoom) {
	m_zoom = std::max(MIN_ZOOM, std::min(MAX_ZOOM, zoom));
	updateToolbar();
	update();
}

void SkyMapView::zoomIn() {
	updateProjection();
	zoomAt(QPointF(m_cx, m_cy), ZOOM_STEP);
}

void SkyMapView::zoomOut() {
	updateProjection();
	zoomAt(QPointF(m_cx, m_cy), 1 / ZOOM_STEP);
}

void SkyMapView::zoomFit() {
	if (m_has_location) {
		setFollow(FollowZenith);
	}
	setZoom(1);
}

void SkyMapView::centerOnZenith() {
	setFollow(m_has_location ? FollowZenith : FollowNone);
}

void SkyMapView::centerOnTelescope() {
	setFollow(m_has_telescope ? FollowTelescope : FollowNone);
}

void SkyMapView::centerOn(double ra, double dec) {
	setFollow(FollowNone);
	setCenter(ra, dec);
	update();
}

/* Zoom keeping the point of the sky under position where it is - unless the
   view follows the zenith or the telescope, then the center stays. */
void SkyMapView::zoomAt(const QPointF &position, double factor) {
	updateProjection();
	double ra = 0, dec = 0;
	const bool anchored = m_follow == FollowNone && unproject(position, ra, dec);
	setZoom(m_zoom * factor);
	if (anchored) {
		for (int i = 0; i < 4; i++) {
			updateProjection();
			QPointF point;
			if (!project(ra, dec, point)) {
				break;
			}
			const QPointF delta = position - point;
			if (std::abs(delta.x()) + std::abs(delta.y()) < 0.5) {
				break;
			}
			double center_ra, center_dec;
			if (!unproject(QPointF(m_cx, m_cy) - delta, center_ra, center_dec)) {
				break;
			}
			setCenter(center_ra, center_dec);
		}
	}
	update();
}

/* The horizon - 90° from the zenith - is 2 units of the projection from the
   center, at zoom 1 it just fits. */
double SkyMapView::fitScale() const {
	return std::max(1.0, std::min(width(), height()) * 0.235);
}

void SkyMapView::updateProjection() {
	if (m_follow == FollowZenith) {
		if (m_has_location) {
			setCenter(localSiderealTime(), m_latitude);
		} else if (m_has_telescope) {
			setCenter(m_telescope_ra, m_telescope_dec);
		} else {
			setCenter(m_center_ra, m_center_dec);
		}
	} else if (m_follow == FollowTelescope && m_has_telescope) {
		setCenter(m_telescope_ra, m_telescope_dec);
	} else {
		setCenter(m_center_ra, m_center_dec);
	}
	m_scale = m_zoom * fitScale();
	m_cx = width() / 2.0;
	m_cy = height() / 2.0;
}

void SkyMapView::updateToolbar() {
	m_zoom_in_button->setEnabled(m_zoom < MAX_ZOOM - 1e-9);
	m_zoom_out_button->setEnabled(m_zoom > MIN_ZOOM + 1e-9);
	m_zenith_button->setEnabled(m_has_location);
	m_zenith_button->setChecked(m_has_location && m_follow == FollowZenith);
	m_telescope_button->setEnabled(m_has_telescope);
	m_telescope_button->setChecked(m_has_telescope && m_follow == FollowTelescope);
	m_reload_button->setEnabled(!m_server_url.isEmpty());
}

// ----------------------------------------------------------------------
// Astronomy
// ----------------------------------------------------------------------

/* Local mean sidereal time in hours, from the clock of this computer. */
double SkyMapView::localSiderealTime() const {
	const double jd = QDateTime::currentMSecsSinceEpoch() / 86400000.0 + 2440587.5;
	const double gmst = 18.697374558 + 24.06570982441908 * (jd - 2451545.0);
	return normalize_ra(gmst + m_longitude / 15.0);
}

/* Altitude and azimuth (N = 0, E = 90) in degrees. */
void SkyMapView::horizontal(double ra, double dec, double lst, double &alt, double &az) const {
	const double ha = (lst - ra) * 15 * DEG;
	const double d = dec * DEG, lat = m_latitude * DEG;
	const double sin_alt = std::sin(lat) * std::sin(d) + std::cos(lat) * std::cos(d) * std::cos(ha);
	alt = std::asin(std::max(-1.0, std::min(1.0, sin_alt))) / DEG;
	az = std::atan2(-std::cos(d) * std::sin(ha), std::sin(d) * std::cos(lat) - std::cos(d) * std::cos(ha) * std::sin(lat)) / DEG;
	if (az < 0) {
		az += 360;
	}
}

void SkyMapView::equatorial(double alt, double az, double lst, double &ra, double &dec) const {
	const double a = alt * DEG, A = az * DEG, lat = m_latitude * DEG;
	const double sin_dec = std::sin(lat) * std::sin(a) + std::cos(lat) * std::cos(a) * std::cos(A);
	dec = std::asin(std::max(-1.0, std::min(1.0, sin_dec))) / DEG;
	const double ha = std::atan2(-std::cos(a) * std::sin(A), std::sin(a) * std::cos(lat) - std::cos(a) * std::sin(lat) * std::cos(A));
	ra = normalize_ra(lst - ha / DEG / 15);
}

// ----------------------------------------------------------------------
// Projection
// ----------------------------------------------------------------------

/* Stereographic projection centered at the view center, north up and east
   to the left. Returns false for the points too far from the center. */
bool SkyMapView::project(double ra, double dec, QPointF &point) const {
	const double d_ra = (ra - m_center_ra) * 15 * DEG;
	const double d = dec * DEG;
	const double sin_dec = std::sin(d), cos_dec = std::cos(d);
	const double cos_d_ra = std::cos(d_ra);
	const double cos_c = m_sin_center_dec * sin_dec + m_cos_center_dec * cos_dec * cos_d_ra;
	if (cos_c < CLIP_COS) {
		return false;
	}
	const double k = 2.0 / (1.0 + cos_c);
	const double x = k * cos_dec * std::sin(d_ra);
	const double y = k * (m_cos_center_dec * sin_dec - m_sin_center_dec * cos_dec * cos_d_ra);
	point = QPointF(m_cx - m_scale * x, m_cy - m_scale * y);
	return true;
}

bool SkyMapView::unproject(const QPointF &point, double &ra, double &dec) const {
	if (m_scale <= 0) {
		return false;
	}
	const double x = (m_cx - point.x()) / m_scale;
	const double y = (m_cy - point.y()) / m_scale;
	const double rho = std::hypot(x, y);
	if (rho < 1e-12) {
		ra = m_center_ra;
		dec = m_center_dec;
		return true;
	}
	const double c = 2 * std::atan(rho / 2);
	const double sin_c = std::sin(c), cos_c = std::cos(c);
	const double sin_dec = cos_c * m_sin_center_dec + y * sin_c * m_cos_center_dec / rho;
	dec = std::asin(std::max(-1.0, std::min(1.0, sin_dec))) / DEG;
	const double d_ra = std::atan2(x * sin_c, rho * m_cos_center_dec * cos_c - y * m_sin_center_dec * sin_c);
	ra = normalize_ra(m_center_ra + d_ra / DEG / 15);
	return true;
}

// ----------------------------------------------------------------------
// Painting
// ----------------------------------------------------------------------

void SkyMapView::paintEvent(QPaintEvent *event) {
	Q_UNUSED(event);
	updateProjection();
	QPainter painter(this);
	painter.fillRect(rect(), BACKGROUND_COLOR);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);
	const double lst = localSiderealTime();

	if (!(m_hidden_layers & LayerGrid)) {
		paintGrid(painter);
	}
	m_label_rects.clear();
	QVector<HorizonLabel> horizon_labels;
	if (m_has_location) {
		/* drawn last, over the ground, but the other labels keep clear of them */
		horizon_labels = horizonLabels(lst);
		for (const HorizonLabel &label : horizon_labels) {
			m_label_rects.append(QFontMetricsF(label.font).boundingRect(label.text).translated(label.origin).adjusted(-2, -1, 2, 1));
		}
	}
	if (!(m_hidden_layers & LayerConstellationLines)) {
		paintConstellationLines(painter);
	}
	paintObjects(painter);
	if (!(m_hidden_layers & LayerConstellationNames)) {
		paintConstellationNames(painter);
	}
	if (m_has_location) {
		if (!(m_hidden_layers & LayerGround)) {
			paintGround(painter, lst);
		}
		paintHorizon(painter, lst, horizon_labels);
	}
	if (m_has_frame && !(m_hidden_layers & LayerCameraFrame)) {
		/* where the telescope points, and where it would for the selection */
		if (m_has_selection) {
			paintFrame(painter, m_selection.ra, m_selection.dec, SELECTION_COLOR, Qt::DashLine);
		}
		if (m_has_telescope) {
			paintFrame(painter, m_telescope_ra, m_telescope_dec, m_slewing ? SLEWING_COLOR : TELESCOPE_COLOR, Qt::SolidLine);
		}
	}
	paintTelescope(painter);
	paintSelection(painter);
	paintInfo(painter, lst);
}

/* A line through points of the sky - broken where it leaves the drawable
   part of the projection. */
void SkyMapView::paintPolyline(QPainter &painter, const QVector<QPointF> &sky_points) {
	/* a jump this long is the projection running away near its limit - it
	   grows with the zoom like everything else */
	const double max_segment = 2.0 * std::max(width(), height()) * std::max(1.0, m_zoom / 8);
	QPolygonF polyline;
	QPointF previous;
	for (const QPointF &sky_point : sky_points) {
		QPointF point;
		if (!project(sky_point.x(), sky_point.y(), point)) {
			if (polyline.size() > 1) {
				painter.drawPolyline(polyline);
			}
			polyline.clear();
			continue;
		}
		if (!polyline.isEmpty() && std::abs(point.x() - previous.x()) + std::abs(point.y() - previous.y()) > max_segment) {
			if (polyline.size() > 1) {
				painter.drawPolyline(polyline);
			}
			polyline.clear();
		}
		polyline.append(point);
		previous = point;
	}
	if (polyline.size() > 1) {
		painter.drawPolyline(polyline);
	}
}

/* A label beside a marker. */
bool SkyMapView::paintLabel(QPainter &painter, const QPointF &point, double offset, const QString &text, const QColor &color) {
	if (text.isEmpty()) {
		return false;
	}
	const double baseline = point.y() - offset * 0.5;
	if (paintText(painter, QPointF(point.x() + offset + 1, baseline), text, color)) {
		return true;
	}
	/* the left side, when the right one is taken */
	const QFontMetricsF metrics(painter.font());
	return paintText(painter, QPointF(point.x() - offset - 1 - metrics.horizontalAdvance(text), baseline), text, color);
}

/* Text at a baseline origin - skipped if it would cover a text already
   drawn, so the more important ones, drawn first, win. */
bool SkyMapView::paintText(QPainter &painter, const QPointF &origin, const QString &text, const QColor &color) {
	const QFontMetricsF metrics(painter.font());
	const QRectF box = metrics.boundingRect(text).translated(origin).adjusted(-2, -1, 2, 1);
	for (const QRectF &taken : m_label_rects) {
		if (taken.intersects(box)) {
			return false;
		}
	}
	m_label_rects.append(box);
	painter.setPen(color);
	painter.drawText(origin, text);
	return true;
}

void SkyMapView::paintGrid(QPainter &painter) {
	const bool fine = m_zoom >= 6;
	const double ra_step = fine ? 0.5 : 1.0;  /* hours */
	const double dec_step = fine ? 5 : 10;    /* degrees */
	QVector<QPointF> line;
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(GRID_COLOR, 1));
	/* meridians stop short of the poles, where they all meet */
	for (double ra = 0; ra < 24 - 1e-9; ra += ra_step) {
		line.clear();
		for (double dec = -90 + dec_step; dec <= 90 - dec_step + 1e-9; dec += 1) {
			line.append(QPointF(ra, dec));
		}
		paintPolyline(painter, line);
	}
	for (double dec = -90 + dec_step; dec < 90 - 1e-9; dec += dec_step) {
		line.clear();
		for (double ra = 0; ra <= 24 + 1e-9; ra += 1.0 / 15) {
			line.append(QPointF(ra, dec));
		}
		painter.setPen(QPen(std::abs(dec) < 1e-9 ? EQUATOR_COLOR : GRID_COLOR, 1));
		paintPolyline(painter, line);
	}
}

void SkyMapView::paintConstellationLines(QPainter &painter) {
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(CONSTELLATION_LINE_COLOR, 1));
	for (const QVector<QPointF> &line : m_constellation_lines) {
		paintPolyline(painter, line);
	}
}

void SkyMapView::paintConstellationNames(QPainter &painter) {
	/* only the big ones while zoomed out */
	const int max_rank = m_zoom < 0.8 ? 1 : (m_zoom < 1.2 ? 2 : 3);
	QFont font = this->font();
	font.setPointSizeF(font.pointSizeF() * 0.9);
	font.setLetterSpacing(QFont::PercentageSpacing, 110);
	painter.setFont(font);
	const QFontMetricsF metrics(font);
	const QRectF bounds = QRectF(rect()).adjusted(-100, -20, 100, 20);
	for (const ConstellationName &constellation : m_constellation_names) {
		QPointF point;
		if (constellation.rank > max_rank || !project(constellation.ra, constellation.dec, point) || !bounds.contains(point)) {
			continue;
		}
		const QString name = constellation.name.toUpper();
		paintText(painter, QPointF(point.x() - metrics.horizontalAdvance(name) / 2, point.y() + metrics.ascent() / 2), name, CONSTELLATION_NAME_COLOR);
	}
	painter.setFont(this->font());
}

/* The faintest deep sky object shown at the current zoom. */
double SkyMapView::deepSkyLimit() const {
	return 7.0 + 1.5 * std::log2(std::max(m_zoom, 1.0));
}

/* The radius an object is drawn with at the current zoom. */
double SkyMapView::objectRadius(const SkyObject &object) const {
	const double zoom_log = std::log2(std::max(m_zoom, 1.0));
	const double size_factor = 1.0 + 0.2 * zoom_log;
	switch (object.type) {
		case ObjectSolarSystem:
			if (object.label == "Sun") {
				return 8 * size_factor;
			}
			if (object.label == "Moon") {
				return 7 * size_factor;
			}
			return 3.5 * size_factor;
		case ObjectDeepSky:
			return 3.5 + zoom_log;
		case ObjectStar:
			return std::max(0.6, std::min(4.6, (6.8 - object.mag) * 0.42)) * size_factor;
		default:
			return 0;
	}
}

/* The screen vectors of a degree to the north and to the east at a point of
   the sky (point is where it projects). The projection is conformal, so
   around a point it is a rotation and a scale - an outline is drawn with
   these two vectors. */
bool SkyMapView::localAxes(double ra, double dec, const QPointF &point, QPointF &north, QPointF &east) const {
	const double step = 0.01;  /* degrees */
	const double sign = dec + step > 90 ? -1 : 1;
	QPointF moved;
	if (!project(ra, dec + sign * step, moved)) {
		return false;
	}
	north = (moved - point) * (sign / step);
	const double cos_dec = std::max(1e-6, std::cos(dec * DEG));
	if (!project(ra + step / cos_dec / 15, dec, moved)) {
		return false;
	}
	east = (moved - point) / step;
	return true;
}

/* The semi-axes on the screen of the outline of a deep sky object, true if
   the outline is bigger than its marker and so is drawn. */
bool SkyMapView::deepSkyOutline(const SkyObject &object, const QPointF &point, QPointF &major, QPointF &minor) const {
	if (object.type != ObjectDeepSky || object.major <= 0) {
		return false;
	}
	QPointF north, east;
	if (!localAxes(object.ra, object.dec, point, north, east)) {
		return false;
	}
	const double a = object.major / 120.0;  /* arcminutes across to degrees from the center */
	const double b = (object.minor > 0 ? object.minor : object.major) / 120.0;
	const double angle = object.angle * DEG;
	major = (north * std::cos(angle) + east * std::sin(angle)) * a;
	minor = (east * std::cos(angle) - north * std::sin(angle)) * b;
	return std::hypot(major.x(), major.y()) > objectRadius(object) + 1;
}

/* The camera frame centered at a point of the sky, as points of the sky
   along its edges. The image is the gnomonic projection of the sky - its
   rectangle is laid on the plane touching the sky at the center, turned by
   the frame angle, and taken back to the sky. */
QVector<QPointF> SkyMapView::frameOutline(double ra, double dec) const {
	QVector<QPointF> points;
	const double half_width = std::tan(m_frame_width / 2 * DEG), half_height = std::tan(m_frame_height / 2 * DEG);
	const double angle = m_frame_angle * DEG;
	/* the top of the image (up) and its right side in the plane, x to the
	   east and y to the north */
	const double up_x = std::sin(angle), up_y = std::cos(angle);
	const double right_x = std::cos(angle), right_y = -std::sin(angle);
	const double sin_dec0 = std::sin(dec * DEG), cos_dec0 = std::cos(dec * DEG);
	auto add = [&](double s, double t) {
		const double x = s * right_x + t * up_x;
		const double y = s * right_y + t * up_y;
		const double rho = std::hypot(x, y);
		if (rho < 1e-12) {
			points.append(QPointF(ra, dec));
			return;
		}
		const double c = std::atan(rho);
		const double sin_c = std::sin(c), cos_c = std::cos(c);
		const double sin_dec = cos_c * sin_dec0 + y * sin_c * cos_dec0 / rho;
		const double point_dec = std::asin(std::max(-1.0, std::min(1.0, sin_dec))) / DEG;
		const double d_ra = std::atan2(x * sin_c, rho * cos_dec0 * cos_c - y * sin_dec0 * sin_c);
		points.append(QPointF(normalize_ra(ra + d_ra / DEG / 15), point_dec));
	};
	const int steps = 16;
	const double corners[5][2] = {
		{ -half_width, half_height }, { half_width, half_height }, { half_width, -half_height }, { -half_width, -half_height }, { -half_width, half_height }
	};
	for (int edge = 0; edge < 4; edge++) {
		for (int i = 0; i < steps; i++) {
			const double t = (double)i / steps;
			add(corners[edge][0] + (corners[edge + 1][0] - corners[edge][0]) * t, corners[edge][1] + (corners[edge + 1][1] - corners[edge][1]) * t);
		}
	}
	add(corners[4][0], corners[4][1]);
	/* and the middle of the top edge, then a little above it - the mark of
	   the top of the image */
	add(0, half_height);
	add(0, half_height * 1.05 + 1e-6);
	return points;
}

void SkyMapView::paintFrame(QPainter &painter, double ra, double dec, const QColor &color, Qt::PenStyle style) {
	const QVector<QPointF> outline = frameOutline(ra, dec);
	if (outline.size() < 3) {
		return;
	}
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(color, 1.5, style));
	paintPolyline(painter, outline.mid(0, outline.size() - 2));
	/* a short tick out of the top edge */
	QPointF top, above;
	if (project(outline.at(outline.size() - 2).x(), outline.at(outline.size() - 2).y(), top) &&
	    project(outline.last().x(), outline.last().y(), above)) {
		QPointF direction = above - top;
		const double length = std::hypot(direction.x(), direction.y());
		if (length > 1e-12) {
			direction /= length;
			painter.setPen(QPen(color, 1.5));
			painter.drawLine(top, top + direction * 8);
		}
	}
}

/* How a deep sky object fits the camera frame, for the info box. */
QString SkyMapView::frameFit(const SkyObject &object, bool &fits) const {
	fits = true;
	if (!m_has_frame || object.type != ObjectDeepSky || object.major <= 0) {
		return QString();
	}
	const double a = object.major / 60.0, b = (object.minor > 0 ? object.minor : object.major) / 60.0;  /* degrees */
	const double delta = (object.angle - m_frame_angle) * DEG;
	/* the extent of the ellipse along the height and the width of the frame */
	const double along_height = std::hypot(a * std::cos(delta), b * std::sin(delta));
	const double along_width = std::hypot(a * std::sin(delta), b * std::cos(delta));
	const double height_part = along_height / m_frame_height, width_part = along_width / m_frame_width;
	const bool height_limits = height_part >= width_part;
	const double part = height_limits ? height_part : width_part;
	fits = part <= 1;
	const QString dimension = height_limits ? "height" : "width";
	if (fits) {
		return QString("Fits the camera frame, %1% of its %2").arg(std::max(1, (int)std::lround(part * 100))).arg(dimension);
	}
	return QString("Larger than the camera frame, %1% of its %2").arg((int)std::lround(part * 100)).arg(dimension);
}

void SkyMapView::paintObjects(QPainter &painter) {
	const QRectF bounds = QRectF(rect()).adjusted(-10, -10, 10, 10);
	const double zoom_log = std::log2(std::max(m_zoom, 1.0));
	const bool deep_sky = !(m_hidden_layers & LayerDeepSky);
	const double deep_sky_limit = deepSkyLimit();
	auto solar_system_color = [](const SkyObject &object) {
		if (object.label == "Sun") {
			return SUN_COLOR;
		}
		if (object.label == "Moon") {
			return MOON_COLOR;
		}
		return PLANET_COLOR;
	};

	/* the deep sky objects - outlined at their size once that is bigger
	   than the marker, whatever their magnitude */
	if (deep_sky) {
		painter.setBrush(Qt::NoBrush);
		painter.setPen(QPen(DEEP_SKY_COLOR, 1.2));
		const QRectF view = rect();
		for (const SkyObject &object : m_deep_sky) {
			QPointF point;
			if (!project(object.ra, object.dec, point)) {
				continue;
			}
			QPointF major, minor;
			if (deepSkyOutline(object, point, major, minor)) {
				const double extent = std::hypot(major.x(), major.y());
				if (!view.adjusted(-extent, -extent, extent, extent).contains(point)) {
					continue;
				}
				const int steps = std::max(32, std::min(240, (int)(extent / 2)));
				QPolygonF outline;
				for (int i = 0; i < steps; i++) {
					const double t = 2 * PI * i / steps;
					outline.append(point + major * std::cos(t) + minor * std::sin(t));
				}
				painter.drawPolygon(outline);
			} else if (deep_sky_magnitude(object.mag) <= deep_sky_limit && bounds.contains(point)) {
				const double radius = objectRadius(object);
				painter.drawEllipse(point, radius, radius);
			}
		}
	}

	painter.setPen(Qt::NoPen);
	painter.setBrush(STAR_COLOR);
	for (const SkyObject &star : m_stars) {
		QPointF point;
		if (project(star.ra, star.dec, point) && bounds.contains(point)) {
			const double radius = objectRadius(star);
			painter.drawEllipse(point, radius, radius);
		}
	}

	/* the disks of the Sun, the Moon and the planets are kept free of labels */
	QVector<QRectF> disks;
	for (const SkyObject &object : m_solar_system) {
		QPointF point;
		if (project(object.ra, object.dec, point) && bounds.contains(point)) {
			const QColor color = solar_system_color(object);
			const double radius = objectRadius(object);
			painter.setPen(QPen(color.darker(160), 1));
			painter.setBrush(color);
			painter.drawEllipse(point, radius, radius);
			disks.append(QRectF(point.x() - radius, point.y() - radius, 2 * radius, 2 * radius).adjusted(1, 1, -1, -1));
		}
	}

	if (m_hidden_layers & LayerLabels) {
		return;
	}

	/* The labels, the most important first - a label that would cover one
	   already drawn is left out. */
	m_label_rects += disks;
	QFont font = this->font();
	font.setPointSizeF(font.pointSizeF() * 0.9);
	painter.setFont(font);
	for (const SkyObject &object : m_solar_system) {
		QPointF point;
		if (project(object.ra, object.dec, point) && bounds.contains(point)) {
			paintLabel(painter, point, objectRadius(object) + 1, object.label, solar_system_color(object));
		}
	}
	/* named stars only, more of them as the view zooms in, the brightest
	   (the last ones) first */
	const double star_label_limit = 1.0 + 1.5 * zoom_log;
	for (int i = m_stars.size() - 1; i >= 0; i--) {
		const SkyObject &star = m_stars.at(i);
		QPointF point;
		if (star.mag > star_label_limit) {
			break;
		}
		if (!star.label.isEmpty() && project(star.ra, star.dec, point) && bounds.contains(point)) {
			paintLabel(painter, point, objectRadius(star) + 1, star.label, STAR_LABEL_COLOR);
		}
	}
	if (deep_sky) {
		/* the bright ones, and those outlined big enough to be worth a name */
		const double label_limit = 4.5 + 1.5 * zoom_log;
		for (const SkyObject &object : m_deep_sky) {
			QPointF point;
			if (!project(object.ra, object.dec, point) || !bounds.contains(point)) {
				continue;
			}
			QPointF major, minor;
			const bool outlined = deepSkyOutline(object, point, major, minor);
			if (deep_sky_magnitude(object.mag) > label_limit && (!outlined || std::hypot(major.x(), major.y()) < 20)) {
				continue;
			}
			paintLabel(painter, point, objectRadius(object) + 1, object.label, DEEP_SKY_COLOR);
		}
	}
	painter.setFont(this->font());
}

/* Shade the ground. Each sample is tested in the local frame of the
   projection - inverting the stereographic projection there is a few
   multiplications - and the coarse mask is scaled up smoothly. */
void SkyMapView::paintGround(QPainter &painter, double lst) {
	const int columns = width() / GROUND_STEP + 2;
	const int rows = height() / GROUND_STEP + 2;
	const double key[5] = { m_center_ra, m_center_dec, m_scale, std::floor(lst * 240), m_latitude };
	bool valid = m_ground.width() == columns && m_ground.height() == rows && m_ground_size == size();
	for (int i = 0; valid && i < 5; i++) {
		valid = key[i] == m_ground_key[i];
	}
	if (!valid) {
		/* the zenith in the local frame: x east, y north, w toward the center */
		const double d_ra = (lst - m_center_ra) * 15 * DEG;
		const double sin_lat = std::sin(m_latitude * DEG), cos_lat = std::cos(m_latitude * DEG);
		const double zx = cos_lat * std::sin(d_ra);
		const double zy = m_cos_center_dec * sin_lat - m_sin_center_dec * cos_lat * std::cos(d_ra);
		const double zw = m_sin_center_dec * sin_lat + m_cos_center_dec * cos_lat * std::cos(d_ra);
		const QRgb ground = qPremultiply(GROUND_COLOR.rgba());
		m_ground = QImage(columns, rows, QImage::Format_ARGB32_Premultiplied);
		for (int row = 0; row < rows; row++) {
			QRgb *line = reinterpret_cast<QRgb *>(m_ground.scanLine(row));
			const double y = (m_cy - row * GROUND_STEP) / m_scale;
			for (int column = 0; column < columns; column++) {
				const double x = (m_cx - column * GROUND_STEP) / m_scale;
				const double rho2 = x * x + y * y;
				/* the point of the sphere is (4x, 4y, 4 - rho2) / (4 + rho2) */
				const double sin_alt = 4 * x * zx + 4 * y * zy + (4 - rho2) * zw;
				line[column] = sin_alt < 0 ? ground : 0;
			}
		}
		m_ground_size = size();
		std::copy(key, key + 5, m_ground_key);
	}
	painter.save();
	painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
	painter.drawImage(QRectF(-GROUND_STEP / 2.0, -GROUND_STEP / 2.0, columns * GROUND_STEP, rows * GROUND_STEP), m_ground);
	painter.restore();
}

void SkyMapView::paintHorizon(QPainter &painter, double lst, const QVector<HorizonLabel> &labels) {
	QVector<QPointF> line;
	for (int az = 0; az <= 360; az++) {
		double ra, dec;
		equatorial(0, az, lst, ra, dec);
		line.append(QPointF(ra, dec));
	}
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(HORIZON_COLOR, 1.5));
	paintPolyline(painter, line);

	painter.setPen(HORIZON_COLOR);
	for (const HorizonLabel &label : labels) {
		painter.setFont(label.font);
		painter.drawText(label.origin, label.text);
	}
	painter.setFont(font());
}

QVector<SkyMapView::HorizonLabel> SkyMapView::horizonLabels(double lst) const {
	static const struct {
		double az;
		const char *name;
		bool major;
	} cardinal_points[] = {
		{ 0, "N", true }, { 45, "NE", false }, { 90, "E", true }, { 135, "SE", false },
		{ 180, "S", true }, { 225, "SW", false }, { 270, "W", true }, { 315, "NW", false }
	};
	QFont major_font = font();
	major_font.setBold(true);
	major_font.setPointSizeF(major_font.pointSizeF() * 1.15);
	QFont minor_font = font();
	minor_font.setPointSizeF(minor_font.pointSizeF() * 0.85);
	QVector<HorizonLabel> labels;
	for (const auto &cardinal : cardinal_points) {
		double ra, dec, ra_below, dec_below;
		equatorial(0, cardinal.az, lst, ra, dec);
		equatorial(-1, cardinal.az, lst, ra_below, dec_below);
		QPointF point, below;
		if (!project(ra, dec, point) || !project(ra_below, dec_below, below)) {
			continue;
		}
		/* placed a little below the horizon, into the ground */
		QPointF direction = below - point;
		const double length = std::hypot(direction.x(), direction.y());
		if (length < 1e-9) {
			continue;
		}
		const QPointF center = point + direction / length * (cardinal.major ? 14 : 11);
		HorizonLabel label;
		label.text = cardinal.name;
		label.font = cardinal.major ? major_font : minor_font;
		const QFontMetricsF metrics(label.font);
		label.origin = QPointF(center.x() - metrics.horizontalAdvance(label.text) / 2, center.y() + metrics.ascent() / 2 - 1);
		labels.append(label);
	}
	return labels;
}

void SkyMapView::paintTelescope(QPainter &painter) {
	if (!m_has_telescope) {
		return;
	}
	const QColor color = m_slewing ? SLEWING_COLOR : TELESCOPE_COLOR;
	painter.setBrush(Qt::NoBrush);

	if (m_slewing) {
		QPointF target;
		if (project(m_target_ra, m_target_dec, target)) {
			QVector<QPointF> path;
			path.append(QPointF(m_telescope_ra, m_telescope_dec));
			append_arc(path, m_telescope_ra, m_telescope_dec, m_target_ra, m_target_dec);
			painter.setPen(QPen(TARGET_COLOR, 1, Qt::DashLine));
			paintPolyline(painter, path);
			painter.setPen(QPen(TARGET_COLOR, 1.5));
			painter.drawLine(QPointF(target.x() - 14, target.y()), QPointF(target.x() - 5, target.y()));
			painter.drawLine(QPointF(target.x() + 5, target.y()), QPointF(target.x() + 14, target.y()));
			painter.drawLine(QPointF(target.x(), target.y() - 14), QPointF(target.x(), target.y() - 5));
			painter.drawLine(QPointF(target.x(), target.y() + 5), QPointF(target.x(), target.y() + 14));
		}
	}

	QPointF telescope;
	const QRectF inner = QRectF(rect()).adjusted(4, 4, -4, -4);
	if (project(m_telescope_ra, m_telescope_dec, telescope) && inner.contains(telescope)) {
		painter.setPen(QPen(color, 2));
		painter.drawEllipse(telescope, 11, 11);
		painter.drawLine(QPointF(telescope.x() - 19, telescope.y()), QPointF(telescope.x() - 11, telescope.y()));
		painter.drawLine(QPointF(telescope.x() + 11, telescope.y()), QPointF(telescope.x() + 19, telescope.y()));
		painter.drawLine(QPointF(telescope.x(), telescope.y() - 19), QPointF(telescope.x(), telescope.y() - 11));
		painter.drawLine(QPointF(telescope.x(), telescope.y() + 11), QPointF(telescope.x(), telescope.y() + 19));
		return;
	}

	/* Off the chart - an arrow at its edge points to the telescope. The
	   direction is taken in the local frame, it is right even for the
	   points the projection does not reach. */
	const double d_ra = (m_telescope_ra - m_center_ra) * 15 * DEG;
	const double d = m_telescope_dec * DEG;
	const double u = std::cos(d) * std::sin(d_ra);
	const double v = m_cos_center_dec * std::sin(d) - m_sin_center_dec * std::cos(d) * std::cos(d_ra);
	const double length = std::hypot(u, v);
	if (length < 1e-9) {
		return;
	}
	const QPointF direction(-u / length, -v / length);
	const double half_width = width() / 2.0 - 20, half_height = height() / 2.0 - 20;
	if (half_width <= 0 || half_height <= 0) {
		return;
	}
	const double t = std::min(
		std::abs(direction.x()) > 1e-9 ? half_width / std::abs(direction.x()) : 1e9,
		std::abs(direction.y()) > 1e-9 ? half_height / std::abs(direction.y()) : 1e9
	);
	const QPointF tip = QPointF(m_cx, m_cy) + direction * t;
	const QPointF normal(-direction.y(), direction.x());
	QPolygonF arrow;
	arrow << tip + direction * 9 << tip - direction * 5 + normal * 7 << tip - direction * 5 - normal * 7;
	painter.setPen(QPen(color.darker(150), 1));
	painter.setBrush(color);
	painter.drawPolygon(arrow);
}

void SkyMapView::paintSelection(QPainter &painter) {
	QPointF point;
	if (!m_has_selection || !project(m_selection.ra, m_selection.dec, point) || !rect().contains(point.toPoint())) {
		return;
	}
	const double r = 9, l = 5;
	painter.setBrush(Qt::NoBrush);
	painter.setPen(QPen(SELECTION_COLOR, 1.5));
	const double x = point.x(), y = point.y();
	painter.drawLine(QPointF(x - r, y - r), QPointF(x - r + l, y - r));
	painter.drawLine(QPointF(x - r, y - r), QPointF(x - r, y - r + l));
	painter.drawLine(QPointF(x + r, y - r), QPointF(x + r - l, y - r));
	painter.drawLine(QPointF(x + r, y - r), QPointF(x + r, y - r + l));
	painter.drawLine(QPointF(x - r, y + r), QPointF(x - r + l, y + r));
	painter.drawLine(QPointF(x - r, y + r), QPointF(x - r, y + r - l));
	painter.drawLine(QPointF(x + r, y + r), QPointF(x + r - l, y + r));
	painter.drawLine(QPointF(x + r, y + r), QPointF(x + r, y + r - l));
}

void SkyMapView::paintInfo(QPainter &painter, double lst) {
	const QRectF area = QRectF(rect()).adjusted(0, m_toolbar->geometry().bottom() + 2, 0, 0);
	const QString position_format = QString("%1 %2   %3 %4");
	auto horizontal_text = [&](double ra, double dec) {
		double alt, az;
		horizontal(ra, dec, lst, alt, az);
		return QString("Alt %1%2   Az %3%4").arg(alt, 0, 'f', 1).arg(DEGREE_SIGN).arg(az, 0, 'f', 1).arg(DEGREE_SIGN);
	};

	/* the selected object - top right */
	if (m_has_selection) {
		QVector<InfoLine> lines;
		static const char *type_names[] = { "Star", "Deep sky object", "Solar system", "Point of the sky" };
		lines.append(InfoLine{ m_selection.type == ObjectPosition ? QString(type_names[ObjectPosition]) : m_selection.name, INFO_TEXT_COLOR, true });
		QString type = m_selection.type == ObjectPosition ? QString() : (m_selection.kind.isEmpty() ? QString(type_names[m_selection.type]) : m_selection.kind);
		if (m_selection.mag < 90) {
			type += QString(", mag %1").arg(m_selection.mag, 0, 'f', 1);
		}
		if (m_selection.major > 0) {
			const double minor = m_selection.minor > 0 ? m_selection.minor : m_selection.major;
			type += QString(", %1%2 %3 %4%5").arg(m_selection.major, 0, 'f', 1).arg(MINUTE_SIGN).arg(QChar(0x00D7)).arg(minor, 0, 'f', 1).arg(MINUTE_SIGN);
		}
		if (!type.isEmpty()) {
			lines.append(InfoLine{ type, INFO_DIM_COLOR, false });
		}
		lines.append(InfoLine{ position_format.arg(ALPHA_SIGN).arg(formatRa(m_selection.ra)).arg(DELTA_SIGN).arg(formatDec(m_selection.dec)), INFO_TEXT_COLOR, false });
		if (m_has_location) {
			lines.append(InfoLine{ horizontal_text(m_selection.ra, m_selection.dec), INFO_TEXT_COLOR, false });
			double alt, az;
			horizontal(m_selection.ra, m_selection.dec, lst, alt, az);
			if (alt < 0) {
				lines.append(InfoLine{ "Below the horizon", WARNING_COLOR, false });
			}
		}
		bool fits;
		const QString fit = frameFit(m_selection, fits);
		if (!fit.isEmpty()) {
			lines.append(InfoLine{ fit, fits ? INFO_TEXT_COLOR : WARNING_COLOR, false });
		}
		lines.append(InfoLine{ "Right click for Goto", INFO_DIM_COLOR, false });
		paint_info_box(painter, QRectF(rect()), lines, Qt::AlignTop | Qt::AlignRight, font());
	}

	/* the telescope and the cursor - bottom left */
	QVector<InfoLine> lines;
	if (m_has_telescope) {
		QString text = QString("Telescope   ") + position_format.arg(ALPHA_SIGN).arg(formatRa(m_telescope_ra)).arg(DELTA_SIGN).arg(formatDec(m_telescope_dec));
		if (m_slewing) {
			text += "   slewing";
		}
		lines.append(InfoLine{ text, m_slewing ? SLEWING_COLOR : TELESCOPE_COLOR, false });
	}
	double ra, dec;
	if (m_mouse_inside && !m_toolbar->geometry().contains(m_mouse_position) && unproject(m_mouse_position, ra, dec)) {
		QString text = QString("Cursor   ") + position_format.arg(ALPHA_SIGN).arg(formatRa(ra)).arg(DELTA_SIGN).arg(formatDec(dec));
		if (m_has_location) {
			text += "   " + horizontal_text(ra, dec);
		}
		lines.append(InfoLine{ text, INFO_TEXT_COLOR, false });
	}
	paint_info_box(painter, area, lines, Qt::AlignBottom | Qt::AlignLeft, font());

	/* loading or failure - in the middle while there is nothing to show */
	if (!isLoaded() || (m_failed && m_pending == 0)) {
		QVector<InfoLine> status_lines;
		status_lines.append(InfoLine{ m_status, m_failed ? WARNING_COLOR : INFO_TEXT_COLOR, false });
		paint_info_box(painter, area, status_lines, isLoaded() ? (Qt::AlignTop | Qt::AlignHCenter) : Qt::AlignCenter, font());
	}
}

// ----------------------------------------------------------------------
// Selection
// ----------------------------------------------------------------------

/* The object drawn nearest to position, within PICK_RADIUS of the edge
   of its disk - so a bright star next to a faint one is easy to hit - and
   the brighter one when the position is on both. A position inside the
   outline of a deep sky object is near it, but a marker closer still wins -
   a star or a small galaxy within a big one. */
bool SkyMapView::findObject(const QPointF &position, SkyObject &object) const {
	double best = PICK_RADIUS;
	double best_mag = 0;
	bool found = false;
	const double deep_sky_limit = deepSkyLimit();
	auto test = [&](const SkyObject &candidate) {
		QPointF point;
		if (!project(candidate.ra, candidate.dec, point)) {
			return;
		}
		double distance = 1e9;
		if (candidate.type == ObjectDeepSky) {
			QPointF major, minor;
			const bool outlined = deepSkyOutline(candidate, point, major, minor);
			if (!outlined && deep_sky_magnitude(candidate.mag) > deep_sky_limit) {
				return;  /* not drawn */
			}
			const double det = major.x() * minor.y() - major.y() * minor.x();
			if (outlined && std::abs(det) > 1e-9) {
				const double px = position.x() - point.x(), py = position.y() - point.y();
				const double u = (px * minor.y() - py * minor.x()) / det;
				const double v = (major.x() * py - major.y() * px) / det;
				if (u * u + v * v <= 1) {
					distance = INSIDE_OUTLINE;
				}
			}
		}
		const double dx = point.x() - position.x(), dy = point.y() - position.y();
		if (distance > PICK_RADIUS && (std::abs(dx) > PICK_RADIUS + 20 || std::abs(dy) > PICK_RADIUS + 20)) {
			return;
		}
		distance = std::min(distance, std::max(0.0, std::sqrt(dx * dx + dy * dy) - objectRadius(candidate)));
		const double mag = candidate.type == ObjectSolarSystem ? -100 : candidate.mag;
		if (distance < best - 0.5 || (distance < best + 0.5 && found && mag < best_mag)) {
			best = distance;
			best_mag = mag;
			object = candidate;
			found = true;
		}
	};
	for (const SkyObject &candidate : m_solar_system) {
		test(candidate);
	}
	if (!(m_hidden_layers & LayerDeepSky)) {
		for (const SkyObject &candidate : m_deep_sky) {
			test(candidate);
		}
	}
	for (const SkyObject &candidate : m_stars) {
		test(candidate);
	}
	return found;
}

SkyMapView::SkyObject SkyMapView::positionObject(const QPointF &position) const {
	SkyObject object;
	object.type = ObjectPosition;
	unproject(position, object.ra, object.dec);
	object.name = QString("%1 %2  %3 %4").arg(ALPHA_SIGN).arg(formatRa(object.ra)).arg(DELTA_SIGN).arg(formatDec(object.dec));
	return object;
}

void SkyMapView::select(const SkyObject &object) {
	m_selection = object;
	m_has_selection = true;
	update();
	emit objectSelected(object.name, object.ra, object.dec);
}

void SkyMapView::clearSelection() {
	if (m_has_selection) {
		m_has_selection = false;
		update();
	}
}

// ----------------------------------------------------------------------
// Events
// ----------------------------------------------------------------------

void SkyMapView::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	m_toolbar->adjustSize();
	m_toolbar->move(8, 8);
}

void SkyMapView::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	m_timer->start();
}

void SkyMapView::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	m_timer->stop();
}

void SkyMapView::mousePressEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton) {
		m_pressed = true;
		m_dragging = false;
		m_press_position = m_last_position = event->pos();
	}
	event->accept();
}

void SkyMapView::mouseMoveEvent(QMouseEvent *event) {
	m_mouse_position = event->pos();
	m_mouse_inside = true;
	if (m_pressed && (event->buttons() & Qt::LeftButton)) {
		if (!m_dragging && (event->pos() - m_press_position).manhattanLength() > 4) {
			m_dragging = true;
			setCursor(Qt::ClosedHandCursor);
			if (m_follow != FollowNone) {
				/* stays where following put it */
				updateProjection();
				setFollow(FollowNone);
			}
		}
		if (m_dragging) {
			updateProjection();
			double ra, dec;
			const QPointF delta = event->pos() - m_last_position;
			if (unproject(QPointF(m_cx, m_cy) - delta, ra, dec)) {
				setCenter(ra, dec);
			}
			m_last_position = event->pos();
		}
	}
	event->accept();
	update();
}

void SkyMapView::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton && m_pressed) {
		m_pressed = false;
		if (m_dragging) {
			m_dragging = false;
			setCursor(Qt::CrossCursor);
		} else {
			updateProjection();
			SkyObject object;
			if (findObject(event->pos(), object)) {
				select(object);
			} else {
				clearSelection();
			}
		}
		update();
	}
	event->accept();
}

void SkyMapView::mouseDoubleClickEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton) {
		updateProjection();
		double ra, dec;
		if (unproject(event->pos(), ra, dec)) {
			centerOn(ra, dec);
		}
	}
	event->accept();
}

void SkyMapView::wheelEvent(QWheelEvent *event) {
	const int delta = event->angleDelta().y();
	if (delta != 0) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
		const QPointF position = event->position();
#else
		const QPointF position = event->posF();
#endif
		zoomAt(position, std::pow(1.0015, delta));
	}
	event->accept();
}

void SkyMapView::contextMenuEvent(QContextMenuEvent *event) {
	updateProjection();
	const QPointF position = event->pos();
	SkyObject object;
	if (!findObject(position, object)) {
		object = positionObject(position);
	}
	select(object);

	bool below_horizon = false;
	if (m_has_location) {
		double alt, az;
		horizontal(object.ra, object.dec, localSiderealTime(), alt, az);
		below_horizon = alt < 0;
	}
	const QString short_name = object.type == ObjectPosition ? QString("this point") : (object.label.isEmpty() ? object.name : object.label);

	QMenu menu(this);
	QAction *title_action = menu.addAction(object.name);
	title_action->setEnabled(false);
	menu.addSeparator();
	QAction *goto_action = menu.addAction(below_horizon ? QString("Goto %1 (below the horizon)").arg(short_name) : QString("Goto %1").arg(short_name));
	goto_action->setIcon(QIcon(":resource/play.png"));
	goto_action->setEnabled(!below_horizon);
	menu.addSeparator();
	QAction *frame_action = menu.addAction(object.type == ObjectPosition ? QString("Frame this point") : QString("Frame %1").arg(short_name));
	frame_action->setEnabled(m_has_frame);
	if (!m_has_frame) {
		frame_action->setText(frame_action->text() + " (camera frame unknown)");
	}
	QAction *center_action = menu.addAction("Center here");
	QAction *telescope_action = menu.addAction("Center on telescope");
	telescope_action->setEnabled(m_has_telescope);
	QAction *zenith_action = menu.addAction("Center on zenith");
	zenith_action->setEnabled(m_has_location);

	QAction *chosen = menu.exec(event->globalPos());
	if (chosen == goto_action) {
		emit gotoRequested(object.name, object.ra, object.dec);
	} else if (chosen == frame_action) {
		zoomToFrame(object.ra, object.dec);
	} else if (chosen == center_action) {
		centerOn(object.ra, object.dec);
	} else if (chosen == telescope_action) {
		centerOnTelescope();
	} else if (chosen == zenith_action) {
		centerOnZenith();
	}
	event->accept();
}

void SkyMapView::keyPressEvent(QKeyEvent *event) {
	const double pan = std::min(width(), height()) / 8.0;
	QPointF delta;
	switch (event->key()) {
		case Qt::Key_Plus:
		case Qt::Key_Equal:
			zoomIn();
			return;
		case Qt::Key_Minus:
			zoomOut();
			return;
		case Qt::Key_0:
		case Qt::Key_Home:
			zoomFit();
			return;
		case Qt::Key_Escape:
			clearSelection();
			return;
		case Qt::Key_Left:
			delta = QPointF(-pan, 0);
			break;
		case Qt::Key_Right:
			delta = QPointF(pan, 0);
			break;
		case Qt::Key_Up:
			delta = QPointF(0, -pan);
			break;
		case Qt::Key_Down:
			delta = QPointF(0, pan);
			break;
		default:
			QWidget::keyPressEvent(event);
			return;
	}
	updateProjection();
	double ra, dec;
	if (unproject(QPointF(m_cx, m_cy) + delta, ra, dec)) {
		centerOn(ra, dec);
	}
}

void SkyMapView::leaveEvent(QEvent *event) {
	QWidget::leaveEvent(event);
	m_mouse_inside = false;
	update();
}

// ----------------------------------------------------------------------
// Formatting
// ----------------------------------------------------------------------

QString SkyMapView::formatRa(double ra) {
	int tenths = (int)std::lround(normalize_ra(ra) * 36000);
	if (tenths >= 24 * 36000) {
		tenths -= 24 * 36000;
	}
	const int hours = tenths / 36000;
	const int minutes = (tenths / 600) % 60;
	const double seconds = (tenths % 600) / 10.0;
	return QString("%1h %2m %3s").arg(hours, 2, 10, QChar('0')).arg(minutes, 2, 10, QChar('0')).arg(seconds, 4, 'f', 1, QChar('0'));
}

QString SkyMapView::formatDec(double dec) {
	const QChar sign = dec < 0 ? QChar('-') : QChar('+');
	const int total = (int)std::lround(std::abs(dec) * 3600);
	const int degrees = total / 3600;
	const int minutes = (total / 60) % 60;
	const int seconds = total % 60;
	return QString("%1%2%3 %4%5 %6%7")
		.arg(sign)
		.arg(degrees, 2, 10, QChar('0')).arg(DEGREE_SIGN)
		.arg(minutes, 2, 10, QChar('0')).arg(MINUTE_SIGN)
		.arg(seconds, 2, 10, QChar('0')).arg(SECOND_SIGN);
}
