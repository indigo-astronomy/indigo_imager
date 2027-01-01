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

#ifndef __SCHEDULERPROJECTFIELD_H
#define __SCHEDULERPROJECTFIELD_H

#include <QAbstractListModel>
#include <QComboBox>
#include <QPointer>
#include <QVector>

class QCompleter;
class SchedulerAccounting;
struct SchedulerProject;

/* The projects of the accounting as a list: it has no data of its own, the rows are read from the accounting. */
class SchedulerProjectList : public QAbstractListModel {
	Q_OBJECT
public:
	enum Role {
		SearchRole = Qt::UserRole,	// the ID and the title, what the typed text is searched in
		TitleRole,
		TimeRole,	// "8h35 left", empty while the accounting is off
		NoTimeRole	// the tasks of the project wait for hours
	};
	explicit SchedulerProjectList(QObject *parent) : QAbstractListModel(parent) {}

	void setAccounting(SchedulerAccounting *accounting);
	/* the projects or their titles are others */
	void reload();
	/* only their times are */
	void refresh();
	int rowOf(const QString& project) const;

	int rowCount(const QModelIndex& parent = QModelIndex()) const override;
	QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
	QPointer<SchedulerAccounting> m_accounting;
	QVector<QString> m_keys;
};

/* A field for the project of a task: any text can be typed, the projects with it in their ID or title are listed
   below and the arrow lists all of them. The list is as wide as the titles need, at most to the edge of the window. */
class SchedulerProjectField : public QComboBox {
	Q_OBJECT
public:
	explicit SchedulerProjectField(QWidget *parent = nullptr);

	/* without it the field takes any text and has no list */
	void setAccounting(SchedulerAccounting *accounting);

	QString project() const { return currentText().trimmed(); }
	void setProject(const QString& project);
	/* the accounting is on: a task without a project will not run */
	bool isRequired() const;
	/* the accounting is on and does not know the project, so its task will not run; not while one is picked */
	bool isUnknown() const;

	void showPopup() override;

signals:
	/* the text or what isUnknown() tells may be other */
	void changed();

protected:
	bool eventFilter(QObject *object, QEvent *event) override;

private:
	void fitList();

	QPointer<SchedulerAccounting> m_accounting;
	SchedulerProjectList *m_projects;
	QCompleter *m_completer;
};

#endif // __SCHEDULERPROJECTFIELD_H
