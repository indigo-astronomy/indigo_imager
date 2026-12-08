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

#ifndef __INDIGOSEQUENCE_H
#define __INDIGOSEQUENCE_H

#include <QWidget>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QFrame>
#include <QMenu>
#include <QLineEdit>
#include "IndigoSequenceItem.h"
#include "IndigoSequenceParser.h"

class IndigoSequence : public QWidget {
	Q_OBJECT

public:
	explicit IndigoSequence(QWidget *parent = nullptr);

	void addItem(IndigoSequenceItem *item);
	void removeItem(IndigoSequenceItem* item);

	int itemCount() const;
	int executedItemCount() const;
	QList<IndigoSequenceItem *> getItems() const;
	IndigoSequenceItem* getItemAt(int index) const;
	int getItemIndexByExecutedStep(int executedIndex) const;

	void scrollToItem(int index);

	QString getSequenceName() const { return sequenceNameEdit->text(); }
	void setSequenceName(const QString& name) { sequenceNameEdit->setText(name); }

	void viewFromFunctionCalls(const QVector<FunctionCall>& calls);
	/* the calls of the steps on the variable of the sequence, by default the one the steps were loaded with */
	const QVector<FunctionCall> functionCallsFromView(const QString& objectName = QString()) const;
	/* the name of the variable of the sequence in the script, "sequence" unless a loaded script names it otherwise */
	QString sequenceVariable() const { return m_sequence_variable; }

	void saveSequence();
	void loadSequence();

	double totalExposure() const;

	void loadScriptToView(const QString& script);
	QString makeScriptFromView() const;

	/* Loads the script only if the editor can show all of it: every statement is
	   a known step and the script made from the view has the same steps and
	   values. Otherwise the view is left empty and error says why. */
	bool loadScriptExact(const QString& script, QString *error);

	/* A scheduler task body: the sequence is named scheduler_task.name, target
	   steps can use the task target, and the file and name tools are hidden, as
	   the task editor has its own. Set before items are added. */
	void setTaskMode(bool taskMode);
	bool isTaskMode() const { return m_taskMode; }
	void clear();

	/* A card above the steps for what the steps belong to, like the header of a
	   scheduler task: a title and label and value pairs, one per line, empty ones are left out.
	   It scrolls with the steps, a double click on it emits headerActivated(). */
	void setHeaderCard(const QString& title, const QList<QPair<QString, QString>>& details, const QString& toolTip = QString());
	void hideHeaderCard();

	void setDragSourceWidget(IndigoSequenceItem* widget) { dragSourceWidget = widget; }
	IndigoSequenceItem* getDragSourceWidget() const { return dragSourceWidget; }

signals:
	void requestSequence();
	void enable(bool enabled);
	void setSequenceIdle();
	void headerActivated();
	// the steps were added, removed, moved, edited or loaded, sent from the event loop
	void changed();

public slots:
	void setEnabledState(bool enabled);
	void setIdle();
	void notifyChanged();

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void showDropIndicator(int insertAt);
	void placeOverlay();
	bool eventFilter(QObject *object, QEvent *event) override;
	int determineInsertPosition(const QPoint &pos);
	int getIndexOfItem(IndigoSequenceItem* item) const;

private slots:
	void addItemFromMenu();
	void onNumericRangeChanged(const QString& type, int paramId, double min, double max);
	void onNumericIncrementChanged(const QString& type, int paramId, double increment);
	void onComboOptionsChanged(const QString& type, int paramId, const QStringList& options);

private:
	QVBoxLayout *layout;
	QScrollArea *scrollArea;
	// the scrolled widget: the header card and the container of the steps
	QWidget *scrollContent;
	QWidget *headerHolder;
	QLabel *headerTitle;
	QLabel *headerDetails;
	QWidget *container;
	QVBoxLayout *containerLayout;
	QFrame *dropIndicator;
	QPoint contextMenuPos;
	IndigoSequenceItem* dragSourceWidget;
	QLineEdit* sequenceNameEdit;

	QToolButton *m_download_sequence_button;
	QToolButton *m_load_sequence_button;
	QToolButton *m_save_sequence_button;
	QLabel* overlayPrompt;

	bool isEnabledState;
	bool m_taskMode = false;
	QString m_sequence_variable = "sequence";
	/* the comment lines of the script before the constructor, before start() and after the last call */
	QStringList m_constructor_comments;
	QStringList m_start_comments;
	QStringList m_end_comments;
	bool m_change_pending = false;
};

#endif // __INDIGOSEQUENCE_H