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

#pragma once

#include <QWidget>
#include <QVector>
#include <QString>
#include <QPointF>
#include <QRectF>
#include <QImage>
#include <QFont>

class QNetworkAccessManager;
class QJsonObject;
class QToolButton;
class QTimer;
class QPainter;

/**
 * SkyMapView - an interactive star chart showing where the telescope points.
 *
 * The chart is drawn from the data the INDIGO server publishes for its web
 * applications: /data/stars.json (stars and the solar system bodies),
 * /data/dsos.json (deep sky objects), /data/constellations.lines.json and
 * /data/constellations.json. setServerUrl() points the view at a server and
 * loads them over HTTP.
 *
 * The sky is drawn in the stereographic projection, north up and east to the
 * left - the way it is seen looking up. Once the site location is known the
 * horizon is drawn, the ground below it is shaded, and the view keeps the
 * zenith in its center until it is panned away.
 *
 * Left click selects the star or object nearest to the click, dragging pans
 * the chart and the wheel zooms it. Right click opens a context menu with a
 * goto to the object clicked, or to the point of the sky if there is none.
 *
 * For framing, deep sky objects of known size are outlined at their size and
 * orientation once the zoom makes them bigger than their marker, and the
 * camera frame - the field of view of the camera, see setCameraFrame() - is
 * drawn at the telescope and at the selected object.
 *
 * Right ascension is in hours, declination, latitude and longitude are in
 * degrees. Like DomeView the widget is plain Qt - it does not depend on the
 * INDIGO headers, the caller feeds it the property values.
 */
class SkyMapView : public QWidget {
	Q_OBJECT

public:
	enum ObjectType {
		ObjectStar = 0,
		ObjectDeepSky,
		ObjectSolarSystem,
		ObjectPosition  /**< a point of the sky, not a catalog object */
	};

	/** The layers that can be hidden, the bits of setHiddenLayers(). Zero -
	 *  the default - shows them all. */
	enum Layer {
		LayerConstellationLines = 0x01,
		LayerConstellationNames = 0x02,
		LayerGrid = 0x04,
		LayerDeepSky = 0x08,
		LayerLabels = 0x10,
		LayerGround = 0x20,
		LayerCameraFrame = 0x40
	};

	struct SkyObject {
		ObjectType type = ObjectPosition;
		QString label;     /**< short name drawn on the chart */
		QString name;      /**< full name for the menu and the info box */
		double ra = 0;     /**< hours */
		double dec = 0;    /**< degrees */
		double mag = 99;
		QString kind;      /**< the kind of a deep sky object, e.g. "Galaxy" */
		double major = 0;  /**< size of a deep sky object, arcminutes, 0 if unknown */
		double minor = 0;  /**< arcminutes */
		double angle = 0;  /**< position angle of the major axis, degrees east of north */
	};

	/** A deep sky object of a catalog, named like those of the server: id is
	 *  the catalog designation ("NGC224"), names the other names separated by
	 *  commas ("M31, Andromeda Galaxy"). mag is 0 or more than 90 if unknown. */
	static SkyObject deepSkyObject(const QString &id, const QString &names, const QString &kind, double ra, double dec, double mag, double major, double minor, double angle);

	explicit SkyMapView(QWidget *parent = nullptr);

	// ------------------------------------------------------------------
	// Data source
	// ------------------------------------------------------------------

	/** The INDIGO server to load the chart from, e.g. "http://host:7624".
	 *  Loads the chart if the server changed, or if the last load failed. */
	void setServerUrl(const QString &url);
	QString serverUrl() const { return m_server_url; }

	/** Load the chart again from the current server. */
	void reload();

	bool isLoaded() const { return !m_stars.isEmpty(); }
	QString status() const { return m_status; }

	/** Deep sky objects with their sizes - e.g. the catalog built into the
	 *  application - to draw instead of the server's /data/dsos.json, which
	 *  has no sizes. An empty catalog goes back to the server's. */
	void setDeepSkyCatalog(const QVector<SkyObject> &objects);

	// ------------------------------------------------------------------
	// Telescope and site - the values of the INDIGO properties
	// ------------------------------------------------------------------

	/** MOUNT_EQUATORIAL_COORDINATES - where the telescope points. While it
	 *  slews the target is marked as well, joined to the telescope. */
	void setTelescopeCoordinates(double ra, double dec, double target_ra, double target_dec, bool slewing);
	void clearTelescope();
	bool hasTelescope() const { return m_has_telescope; }

	/** GEOGRAPHIC_COORDINATES - the site, needed for the horizon. */
	void setLocation(double latitude, double longitude);
	void clearLocation();
	bool hasLocation() const { return m_has_location; }

	// ------------------------------------------------------------------
	// Camera frame
	// ------------------------------------------------------------------

	/** The field of view of the camera in degrees - CCD_LENS_FOV of the
	 *  imager agent or the frame size of a plate solve. */
	void setCameraFrame(double width, double height);
	void clearCameraFrame();
	bool hasCameraFrame() const { return m_has_frame; }
	double cameraFrameWidth() const { return m_frame_width; }
	double cameraFrameHeight() const { return m_frame_height; }

	/** The rotation of the camera frame - the position angle of the top of
	 *  the image, degrees east of north, as a plate solve reports it. */
	void setCameraFrameAngle(double angle);
	double cameraFrameAngle() const { return m_frame_angle; }

	/** Center on a point of the sky and zoom in so the camera frame fills
	 *  the view. */
	void zoomToFrame(double ra, double dec);

	// ------------------------------------------------------------------
	// View
	// ------------------------------------------------------------------

	void setHiddenLayers(int layers);
	int hiddenLayers() const { return m_hidden_layers; }

	void zoomIn();
	void zoomOut();
	/** Zoom out so that the whole sky above the horizon fits. */
	void zoomFit();

	/** Keep the zenith in the center (needs the site location). */
	void centerOnZenith();
	/** Keep the telescope in the center, following it as it moves. */
	void centerOnTelescope();
	/** Center on a point of the sky and stay there. */
	void centerOn(double ra, double dec);

	/** The selected object, if any. */
	bool hasSelection() const { return m_has_selection; }
	SkyObject selection() const { return m_selection; }
	void clearSelection();

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

signals:
	/** A star, an object or a point of the sky was selected. */
	void objectSelected(const QString &name, double ra, double dec);
	/** Goto was picked from the context menu. */
	void gotoRequested(const QString &name, double ra, double dec);
	/** The loading state changed, the text is suitable for a status line. */
	void statusChanged(const QString &status);

protected:
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	enum Follow {
		FollowNone = 0,
		FollowZenith,
		FollowTelescope
	};

	enum DataFile {
		FileStars = 0,
		FileDeepSky,
		FileConstellationLines,
		FileConstellationNames,
		FileCount
	};

	struct ConstellationName {
		QString name;
		double ra;
		double dec;
		int rank;
	};

	/* N, NE, E... placed just below the horizon */
	struct HorizonLabel {
		QString text;
		QFont font;
		QPointF origin;
	};

	// Loading
	void requestFile(DataFile file);
	void parseFile(DataFile file, const QJsonObject &root);
	void setStatus(const QString &status);

	// View state
	void setCenter(double ra, double dec);
	void setFollow(Follow follow);
	void setZoom(double zoom);
	void zoomAt(const QPointF &position, double factor);
	void updateProjection();
	void updateToolbar();
	double fitScale() const;

	// Astronomy
	double localSiderealTime() const;
	void horizontal(double ra, double dec, double lst, double &alt, double &az) const;
	void equatorial(double alt, double az, double lst, double &ra, double &dec) const;

	// Projection - right ascension in hours, declination in degrees
	bool project(double ra, double dec, QPointF &point) const;
	bool unproject(const QPointF &point, double &ra, double &dec) const;

	// Painting
	void paintGrid(QPainter &painter);
	void paintConstellationLines(QPainter &painter);
	void paintConstellationNames(QPainter &painter);
	void paintObjects(QPainter &painter);
	void paintGround(QPainter &painter, double lst);
	QVector<HorizonLabel> horizonLabels(double lst) const;
	void paintHorizon(QPainter &painter, double lst, const QVector<HorizonLabel> &labels);
	void paintTelescope(QPainter &painter);
	void paintSelection(QPainter &painter);
	void paintInfo(QPainter &painter, double lst);
	void paintPolyline(QPainter &painter, const QVector<QPointF> &sky_points);
	bool paintLabel(QPainter &painter, const QPointF &point, double offset, const QString &text, const QColor &color);
	bool paintText(QPainter &painter, const QPointF &origin, const QString &text, const QColor &color);
	double deepSkyLimit() const;
	double objectRadius(const SkyObject &object) const;
	bool localAxes(double ra, double dec, const QPointF &point, QPointF &north, QPointF &east) const;
	bool deepSkyOutline(const SkyObject &object, const QPointF &point, QPointF &major, QPointF &minor) const;
	QVector<QPointF> frameOutline(double ra, double dec) const;
	void paintFrame(QPainter &painter, double ra, double dec, const QColor &color, Qt::PenStyle style);
	QString frameFit(const SkyObject &object, bool &fits) const;

	// Selection
	bool findObject(const QPointF &position, SkyObject &object) const;
	void select(const SkyObject &object);
	SkyObject positionObject(const QPointF &position) const;

	static QString formatRa(double ra);
	static QString formatDec(double dec);

	QNetworkAccessManager *m_network;
	QString m_server_url;
	QString m_status;
	int m_generation = 0;
	int m_pending = 0;
	bool m_failed = false;
	QString m_error;

	QVector<SkyObject> m_stars;
	QVector<SkyObject> m_deep_sky;
	bool m_deep_sky_catalog = false;  /**< m_deep_sky came from setDeepSkyCatalog() */
	QVector<SkyObject> m_solar_system;
	QVector<QVector<QPointF>> m_constellation_lines;  /**< points are (ra, dec) */
	QVector<ConstellationName> m_constellation_names;
	QVector<QRectF> m_label_rects;  /**< the texts drawn so far, they do not overlap */

	bool m_has_telescope = false;
	double m_telescope_ra = 0;
	double m_telescope_dec = 0;
	double m_target_ra = 0;
	double m_target_dec = 0;
	bool m_slewing = false;

	bool m_has_location = false;
	double m_latitude = 0;
	double m_longitude = 0;

	bool m_has_selection = false;
	SkyObject m_selection;

	bool m_has_frame = false;
	double m_frame_width = 0;   /**< degrees */
	double m_frame_height = 0;  /**< degrees */
	double m_frame_angle = 0;   /**< degrees east of north */

	int m_hidden_layers = 0;

	// View - center in hours and degrees, zoom relative to fitScale()
	Follow m_follow = FollowZenith;
	bool m_view_placed = false;
	double m_center_ra = 0;
	double m_center_dec = 0;
	double m_zoom = 1;

	// Projection state, see updateProjection()
	double m_sin_center_dec = 0;
	double m_cos_center_dec = 1;
	double m_scale = 1;
	double m_cx = 0;
	double m_cy = 0;

	// Mouse
	QPoint m_press_position;
	QPoint m_last_position;
	QPoint m_mouse_position;
	bool m_mouse_inside = false;
	bool m_pressed = false;
	bool m_dragging = false;

	// Ground shading, recomputed only when the view or the sky moves
	QImage m_ground;
	QSize m_ground_size;
	double m_ground_key[5] = { 0, 0, 0, 0, 0 };

	QTimer *m_timer;
	QWidget *m_toolbar;
	QToolButton *m_zoom_in_button;
	QToolButton *m_zoom_out_button;
	QToolButton *m_fit_button;
	QToolButton *m_zenith_button;
	QToolButton *m_telescope_button;
	QToolButton *m_reload_button;
};
