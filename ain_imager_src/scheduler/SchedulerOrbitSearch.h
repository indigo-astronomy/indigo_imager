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


#ifndef __SCHEDULERORBITSEARCH_H
#define __SCHEDULERORBITSEARCH_H

#include <QDialog>
#include <QList>
#include <QString>

class QLineEdit;
class QCheckBox;
class QListWidget;
class QListWidgetItem;
class QLabel;
class QPushButton;
class QNetworkAccessManager;
class QNetworkReply;

/* a comet or an asteroid found by its name, with the value of @orbit */
struct SchedulerOrbitFound {
	QString name;		// as shown, and the name of a new task
	QString elements;	// the value of @orbit, empty while it is to be looked up
	QString source;		// "JPL", or the name of the file
	QString lookup;		// the designation to look up at JPL when there are no elements yet
};

/* Finds the orbital elements of a comet or an asteroid by its name: at JPL, the Small-Body
   Database for the object and Horizons for its osculating elements of today, and in the
   MPCORB.DAT or CometEls.txt files of the Minor Planet Center the user has. */
class SchedulerOrbitSearch : public QDialog {
	Q_OBJECT

public:
	explicit SchedulerOrbitSearch(QWidget *parent = nullptr);

	/* the file that keeps the element files of the user, one path a line; without it they are not kept */
	static void setFilesConfig(const QString& path);
	static QStringList files();
	static void setFiles(const QStringList& files);

	/* the lines of a file of the Minor Planet Center whose designation or name contains the text */
	static QList<SchedulerOrbitFound> searchFile(const QString& path, const QString& text, int limit = 50);
	/* the answer of the SBDB API: the matching objects, to be looked up, or one object with its elements
	   of the database, its SPK ID and whether it is a comet; without either the message says why */
	static QList<SchedulerOrbitFound> fromSbdb(const QByteArray& json, QString *message, QString *spkid, bool *comet);
	/* the osculating elements of the answer of the Horizons API, empty without */
	static QString fromHorizons(const QByteArray& json, bool comet);

	/* the text to search, selected to be replaced or searched with Enter */
	void setText(const QString& text);

	QString selectedName() const { return m_selected_name; }
	QString selectedElements() const { return m_selected_elements; }

protected:
	void showEvent(QShowEvent *event) override;

private:
	void search();
	void lookup(const QString& designation, bool use);
	void horizons(const SchedulerOrbitFound& found, const QString& spkid, bool comet, bool use);
	void addFound(const QList<SchedulerOrbitFound>& found);
	void showSelected();
	void use(QListWidgetItem *item);
	void chooseFiles();
	void updateFilesTip();
	void setStatus(const QString& text);
	void finishedOne();

	QLineEdit *m_search;
	QCheckBox *m_online;
	QPushButton *m_files;
	QListWidget *m_list;
	QLabel *m_details;
	QLabel *m_status;
	QPushButton *m_use;
	QNetworkAccessManager *m_network;
	int m_pending = 0;
	int m_generation = 0;
	QStringList m_notes;
	QString m_selected_name;
	QString m_selected_elements;
};

#endif // __SCHEDULERORBITSEARCH_H
