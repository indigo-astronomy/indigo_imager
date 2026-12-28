// Copyright (c) 2025 Rumen G.Bogdanovski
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

#ifndef __INDIGOSEQUENCEITEM_H
#define __INDIGOSEQUENCEITEM_H

#include <QWidget>
#include <QLabel>
#include <QToolButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QMap>
#include <QVariant>
#include <QFrame>
#include <QMouseEvent>
#include <SequenceItemModel.h>

class IndigoSequence;

class IndigoSequenceItem : public QWidget {
	Q_OBJECT

public:
	explicit IndigoSequenceItem(const QString &type, QWidget *parent = nullptr);
	QString getType() const;
	void setParameter(int paramName, const QVariant &value);
	QVariant getParameter(int paramName) const;
	void setComboBoxItems(const QStringList &items);
	QString getComboBoxSelectedItem() const;
	void addItem(IndigoSequenceItem *item);
	QVBoxLayout* getRepeatLayout() { return repeatLayout; }
	void clearItems();

	void showDragOverlay();
	void hideDragOverlay();

	bool isOmitted() const { return m_omitted; }
	void setOmitted(bool omitted, bool setChildren = true);

	void updateNumericRange(int paramId, double min, double max);
	void updateNestedNumericRanges(const QString& type, int paramId, double min, double max);
	void updateNumericIncrement(int paramId, double increment);
	void updateNestedNumericIncrements(const QString& type, int paramId, double increment);
	void updateComboOptions(int paramId, const QStringList& options);
	void updateNestedComboOptions(const QString& type, int paramId, const QStringList& options);

	void setIdle();
	void setBusy();
	void setAlert();
	void setOk();

	void setIteration(int count);

	/* In a scheduler task the RA and Dec of a step can follow the @target of the
	   task: they are written as scheduler_task.ra and scheduler_task.dec. The rates of
	   an object motion step can follow the @motion of the task in the same way. */
	bool isTaskMode() const { return m_taskMode; }
	bool isTargetBound() const { return m_targetBound; }
	void setTargetBound(bool bound);

	/* The parameters of the step as they are written in the script, optional
	   trailing parameters at their default left out. */
	QStringList scriptParameters() const;

	/* the comment lines of the script before this step, they move with it */
	const QStringList& comments() const { return m_comments; }
	void setComments(const QStringList& comments) { m_comments = comments; }
	/* of a repeat: the comment lines after its last step */
	const QStringList& endComments() const { return m_end_comments; }
	void setEndComments(const QStringList& comments) { m_end_comments = comments; }

	struct ParameterInfo {
		QString label;
		QString widgetType;
	};

	struct WidgetTypeInfo {
		QString label;
		QMap<int, ParameterInfo> parameters;
	};

signals:
	void enable(bool enabled);

public slots:
	void setEnabledState(bool enabled);
	void toggleOmitted();

protected:
	void mousePressEvent(QMouseEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void resetParentSequence();
	// tells the sequence of the step that its steps changed
	void notifyChanged();
	IndigoSequence *parentSequence() const;

private slots:
	void addItemFromMenu();
	void removeWidget();

private:
	QStringList m_comments;
	QStringList m_end_comments;
	QString type;
	QToolButton *statusButton; // Changed from QLabel to QToolButton
	QLabel *typeLabel;
	QToolButton *deleteButton;
	QHBoxLayout *mainLayout;
	QVBoxLayout *outerLayout;
	QFrame *frame;
	QFrame *dropIndicator;
	QPoint contextMenuPos;
	QWidget *overlay;
	QMap<int, QWidget *> parameterWidgets;
	QVBoxLayout *repeatLayout;
	QLabel *iterationLabel;

	bool isEnabledState;
	bool m_omitted = false;
	bool m_taskMode = false;
	bool m_targetBound = false;
	QToolButton *m_targetButton = nullptr;
	QToolButton *m_selectObjectButton = nullptr;
	void updateTargetWidgets();
	void addTargetButton();
	void updateTargetTooltip();

	/* A date and time step (wait_until, break_at) can also take a time of day,
	   which Sequencer.js resolves to its next occurrence, as a task that runs
	   every night needs. */
	QToolButton *m_dateButton = nullptr;
	bool m_timeOfDay = false;
	void setTimeOfDay(bool timeOfDay);

	void setupUI();
	void addInputWidget(const QString &paramName, ParamWidget paramWidget, int key);
	void showDropIndicator(int yPos);
	int determineInsertPosition(const QPoint &pos);
	bool isAncestorOf(QWidget* possibleChild) const;
	int getNestingLevel() const;
	int getIndexOfItem(IndigoSequenceItem* item) const;
};

#endif // __INDIGOSEQUENCEITEM_H