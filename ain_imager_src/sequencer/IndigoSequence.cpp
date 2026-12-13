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

#include "IndigoSequence.h"
#include "SequenceItemModel.h"
#include <QContextMenuEvent>
#include <QAction>
#include <QMenu>
#include <QLabel>
#include <QWidgetAction>
#include <QDrag>
#include <QMimeData>
#include <QWidget>
#include <QScrollBar>
#include <QFrame>
#include <QStyle>
#include <QDebug>
#include <QPainter>
#include <QPixmap>
#include <QFont>
#include <QTimer>
#include <QLayoutItem>
#include <QFileDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QMouseEvent>
#include <functional>

/* the header card of IndigoSequence::setHeaderCard() */
class IndigoSequenceHeaderCard : public QFrame {
public:
	explicit IndigoSequenceHeaderCard(QWidget *parent) : QFrame(parent) {
	}
	std::function<void()> activated;

protected:
	void mouseDoubleClickEvent(QMouseEvent *event) override {
		if (event->button() == Qt::LeftButton && activated) {
			activated();
		}
		event->accept();
	}
};

IndigoSequence::IndigoSequence(QWidget *parent) : QWidget(parent), isEnabledState(true), dragSourceWidget(nullptr) {
	layout = new QVBoxLayout(this);
	scrollArea = new QScrollArea(this);
	scrollContent = new QWidget(scrollArea);
	QVBoxLayout *scrollLayout = new QVBoxLayout(scrollContent);
	scrollLayout->setContentsMargins(0, 0, 0, 0);
	scrollLayout->setSpacing(0);
	container = new QWidget(scrollContent);
	containerLayout = new QVBoxLayout(container);
	containerLayout->setAlignment(Qt::AlignTop);
	container->setLayout(containerLayout);

	// the header card: a frame like the one of the steps, aligned with them
	headerHolder = new QWidget(scrollContent);
	QVBoxLayout *holderLayout = new QVBoxLayout(headerHolder);
	QMargins margins = containerLayout->contentsMargins();
	holderLayout->setContentsMargins(margins.left() + 1, margins.top() + 1, margins.right() + 1, 0);
	IndigoSequenceHeaderCard *card = new IndigoSequenceHeaderCard(headerHolder);
	card->activated = [this]() { emit headerActivated(); };
	card->setObjectName("IndigoSequenceHeader");
	card->setStyleSheet("QFrame#IndigoSequenceHeader { background-color: #282828; border: 1px solid #292929; }");
	QVBoxLayout *cardLayout = new QVBoxLayout(card);
	cardLayout->setContentsMargins(8, 5, 8, 6);
	cardLayout->setSpacing(2);
	headerTitle = new QLabel(card);
	headerTitle->setObjectName("IndigoSequenceHeaderTitle");
	QFont bold = headerTitle->font();
	bold.setBold(true);
	headerTitle->setFont(bold);
	headerTitle->setStyleSheet("background: transparent;");
	headerDetails = new QLabel(card);
	headerDetails->setObjectName("IndigoSequenceHeaderDetails");
	headerDetails->setTextFormat(Qt::RichText);
	headerDetails->setWordWrap(true);
	headerDetails->setStyleSheet("background: transparent;");
	cardLayout->addWidget(headerTitle);
	cardLayout->addWidget(headerDetails);
	holderLayout->addWidget(card);
	headerHolder->setVisible(false);
	// the prompt of an empty sequence follows the bottom of the card
	headerHolder->installEventFilter(this);

	scrollLayout->addWidget(headerHolder);
	scrollLayout->addWidget(container, 1);
	scrollArea->setWidget(scrollContent);
	scrollArea->setWidgetResizable(true);

	layout->addWidget(scrollArea);

	// Create button toolbar
	QHBoxLayout *toolbox = new QHBoxLayout();

	// Add sequence name edit
	sequenceNameEdit = new QLineEdit(this);
	sequenceNameEdit->setPlaceholderText("Sequence Name");
	toolbox->addWidget(sequenceNameEdit);

	// Add buttons aligned right
	toolbox->addStretch();
	m_download_sequence_button = new QToolButton(this);
	m_download_sequence_button->setIcon(QIcon(":resource/download.png"));
	m_download_sequence_button->setToolTip("Download active sequence from server");
	toolbox->addWidget(m_download_sequence_button);
	connect(m_download_sequence_button, &QToolButton::clicked, this, [this]() {
		emit requestSequence();
	});

	m_load_sequence_button = new QToolButton(this);
	m_load_sequence_button->setIcon(QIcon(":resource/folder.png"));
	m_load_sequence_button->setToolTip("Load sequence from file");
	toolbox->addWidget(m_load_sequence_button);
	connect(m_load_sequence_button, &QToolButton::clicked, this, &IndigoSequence::loadSequence);

	m_save_sequence_button = new QToolButton(this);
	m_save_sequence_button->setIcon(QIcon(":resource/save.png"));
	m_save_sequence_button->setToolTip("Save sequence to file");
	toolbox->addWidget(m_save_sequence_button);
	connect(m_save_sequence_button, &QToolButton::clicked, this, &IndigoSequence::saveSequence);

	// Add toolbox to layout
	layout->addLayout(toolbox);

	setLayout(layout);

	// Enable drag and drop
	setAcceptDrops(true);

	dropIndicator = new QFrame(this);
	dropIndicator->setFrameShape(QFrame::HLine);
	dropIndicator->setFrameShadow(QFrame::Sunken);
	// a line of its own colour: the border of the frames of the style does not reach it in the task editor of the scheduler
	dropIndicator->setStyleSheet("QFrame { border: none; border-radius: 0px; background-color: #404040; }");
	dropIndicator->setVisible(false);

	dragSourceWidget = nullptr;

	// Create overlay label
	overlayPrompt = new QLabel("Right-click to add items<br><br>Drag & drop to rearrange", this);
	overlayPrompt->setAlignment(Qt::AlignCenter);
	overlayPrompt->setStyleSheet("QLabel { background-color: rgba(255, 255, 255, 10); color: gray; font-size: 20px; }");
	overlayPrompt->raise();

	// Connect to model signals
	connect(&SequenceItemModel::instance(), &SequenceItemModel::numericRangeChanged,
			this, &IndigoSequence::onNumericRangeChanged);
	connect(&SequenceItemModel::instance(), &SequenceItemModel::numericIncrementChanged,
			this, &IndigoSequence::onNumericIncrementChanged);
	connect(&SequenceItemModel::instance(), &SequenceItemModel::comboOptionsChanged,
			this, &IndigoSequence::onComboOptionsChanged);

	connect(this, &IndigoSequence::enable, this, &IndigoSequence::setEnabledState);
	connect(this, &IndigoSequence::setSequenceIdle, this, &IndigoSequence::setIdle);
}


int IndigoSequence::itemCount() const {
	int totalCount = 0;

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item) continue;

		totalCount++;

		if (item->getType() == "repeat") {
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (nestedItem) {
					totalCount++;
				}
			}
		}
	}

	return totalCount;
}

int IndigoSequence::executedItemCount() const {
	int executedCount = 0;

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item) continue;

		if (!item->isOmitted()) {
			executedCount++;
		}

		if (item->getType() == "repeat") {
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (nestedItem && !nestedItem->isOmitted()) {
					executedCount++;
				}
			}
		}
	}

	return executedCount;
}

void IndigoSequence::addItem(IndigoSequenceItem *item) {
	containerLayout->addWidget(item);
}

QList<IndigoSequenceItem *> IndigoSequence::getItems() const {
	QList<IndigoSequenceItem *> items;
	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem *item = qobject_cast<IndigoSequenceItem *>(containerLayout->itemAt(i)->widget());
		if (item) {
			items.append(item);
		}
	}
	return items;
}

IndigoSequenceItem* IndigoSequence::getItemAt(int index) const {
	if (index < 0) {
		return nullptr;
	}

	int currentIndex = 0;
	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item) {
			continue;
		}

		if (currentIndex == index) {
			return item;
		}
		currentIndex++;

		if (item->getType() == "repeat") {
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (!nestedItem) {
					continue;
				}

				if (currentIndex == index) {
					return nestedItem;
				}
				currentIndex++;
			}
		}
	}

	return nullptr;
}

void IndigoSequence::scrollToItem(int index) {
	IndigoSequenceItem* widget = getItemAt(index);
	if (!widget) {
		return;
	}

	if(widget->getType() == "repeat") {
		widget = getItemAt(++index);
	}

	if (!widget) {
		return;
	}

	scrollArea->ensureWidgetVisible(widget, 50, 2 * widget->height());
}

void IndigoSequence::contextMenuEvent(QContextMenuEvent *event) {
	if (!isEnabledState) return;

	// Only show context menu when right-clicking on the scroll area
	if (!scrollArea->geometry().contains(event->pos())) {
		return;
	}

	QMenu contextMenu(this);
	contextMenuPos = event->pos();

	int insertAt = determineInsertPosition(contextMenuPos);
	showDropIndicator(insertAt);

	QLabel *captionLabel = new QLabel("Select Action :", this);
	QFont boldFont = captionLabel->font();
	boldFont.setBold(true);
	captionLabel->setFont(boldFont);
	captionLabel->setAlignment(Qt::AlignCenter);
	captionLabel->setContentsMargins(5, 5, 5, 5);
	QWidgetAction *captionAction = new QWidgetAction(&contextMenu);
	captionAction->setDefaultWidget(captionLabel);
	contextMenu.addAction(captionAction);
	contextMenu.addSeparator();

	// Add categories
	QMap<QString, QMenu*> submenus;
	const auto& submenuCategories = SequenceItemModel::instance().getCategories();
	const auto& categoryIcons = SequenceItemModel::instance().getCategoryIcons();
	int maxWidth = 0;
	QFontMetrics fm(captionLabel->font());
	for (const auto& category : submenuCategories) {
		if (category.first == __SEPARATOR__) {
			contextMenu.addSeparator();
		} else {
			submenus[category.first] = contextMenu.addMenu(categoryIcons[category.first], category.first);
			QAction *menuAction = submenus[category.first]->menuAction();
			QFont boldFontMenu = menuAction->font();
			boldFontMenu.setBold(true);
			menuAction->setFont(boldFontMenu);
			menuAction->setIconVisibleInMenu(true);

			int itemWidth = fm.horizontalAdvance(category.first);
			maxWidth = qMax(maxWidth, itemWidth);
		}
	}
	contextMenu.setMinimumWidth(maxWidth + 75);

	// Add actions
	const auto& widgetTypes = SequenceItemModel::instance().getWidgetTypes();
	for (const auto& category : submenuCategories) {
		for (const auto& type : category.second) {
			if (type == __SEPARATOR__) {
				submenus[category.first]->addSeparator();
			} else if (widgetTypes.contains(type)) {
				QString actionText = widgetTypes[type].label;
				QAction *action = new QAction(actionText, &contextMenu);
				action->setData(type);

				connect(action, &QAction::triggered, this, &IndigoSequence::addItemFromMenu);

				submenus[category.first]->addAction(action);
			}
		}
	}

	contextMenu.exec(event->globalPos());
	dropIndicator->setVisible(false);
}

void IndigoSequence::addItemFromMenu() {
	QAction *action = qobject_cast<QAction *>(sender());
	if (!action) return;

	QString type = action->data().toString(); // Retrieve the type from the action's data
	IndigoSequenceItem *item = new IndigoSequenceItem(type, this);

	int insertAt = determineInsertPosition(contextMenuPos);
	containerLayout->insertWidget(insertAt, item);
	setIdle();
	notifyChanged();
}

void IndigoSequence::dragEnterEvent(QDragEnterEvent *event) {
	if (!isEnabledState) return;

	if (event->mimeData()->hasFormat("application/x-indigosequenceitem")) {
		event->acceptProposedAction();
	}
}

void IndigoSequence::dragMoveEvent(QDragMoveEvent *event) {
	if (!isEnabledState) return;

	if (event->mimeData()->hasFormat("application/x-indigosequenceitem")) {
		event->acceptProposedAction();
		int insertAt = determineInsertPosition(event->pos());
		showDropIndicator(insertAt);
	}
}

void IndigoSequence::dropEvent(QDropEvent *event) {
	if (!isEnabledState) return;

	dropIndicator->setVisible(false);
	if (dragSourceWidget) {
		dragSourceWidget->hideDragOverlay();
	}

	if (event->mimeData()->hasFormat("application/x-indigosequenceitem")) {
		QByteArray itemData = event->mimeData()->data("application/x-indigosequenceitem");
		QDataStream dataStream(&itemData, QIODevice::ReadOnly);

		QString type;
		bool isOmitted;
		QVariantMap parameters;
		dataStream >> type >> isOmitted >> parameters;

		if (dragSourceWidget) {
			// Clear existing nested items if it's a repeat widget
			if (type == "repeat") {
				dragSourceWidget->clearItems();
			}

			// Move the widget to new position
			containerLayout->removeWidget(dragSourceWidget);
			int insertAt = determineInsertPosition(event->pos());
			containerLayout->insertWidget(insertAt, dragSourceWidget);

			// Check if the parent loop is omitted and propagate the omitted state
			QWidget* parentWidget = dragSourceWidget->parentWidget();
			IndigoSequenceItem* parentItem = qobject_cast<IndigoSequenceItem*>(parentWidget);
			if (parentItem && parentItem->getType() == "repeat" && parentItem->isOmitted()) {
				isOmitted = true;
			}

			dragSourceWidget->setOmitted(isOmitted);

			// Restore parameters
			for (auto it = parameters.begin(); it != parameters.end(); ++it) {
				dragSourceWidget->setParameter(it.key().toInt(), it.value());
			}

			// Restore nested items for repeat widget
			if (type == "repeat") {
				int nestedItemCount;
				dataStream >> nestedItemCount;

				for (int i = 0; i < nestedItemCount; ++i) {
					QString nestedType;
					bool nestedIsOmitted;
					QVariantMap nestedParameters;
					QStringList nestedComments;
					dataStream >> nestedType >> nestedIsOmitted >> nestedParameters >> nestedComments;

					IndigoSequenceItem *nestedItem = new IndigoSequenceItem(nestedType, dragSourceWidget);
					nestedItem->setComments(nestedComments);

					nestedItem->setOmitted(nestedIsOmitted);

					for (auto it = nestedParameters.begin(); it != nestedParameters.end(); ++it) {
						nestedItem->setParameter(it.key().toInt(), it.value());
					}
					dragSourceWidget->addItem(nestedItem);
				}
			}
			dragSourceWidget = nullptr;
		}
		setIdle();
		notifyChanged();
		event->acceptProposedAction();
	}
}

void IndigoSequence::dragLeaveEvent(QDragLeaveEvent *event) {
	Q_UNUSED(event);
	dropIndicator->setVisible(false);
}

void IndigoSequence::showDropIndicator(int insertAt) {
	const int thickness = 2;
	// in the coordinates of the steps, which scroll and may have the header card above them
	QMargins margins = containerLayout->contentsMargins();
	int spacing = containerLayout->spacing();
	int yPos;
	if (containerLayout->count() == 0) {
		yPos = margins.top() / 2;
	} else if (insertAt >= containerLayout->count()) {
		yPos = containerLayout->itemAt(containerLayout->count() - 1)->widget()->geometry().bottom() + 1 + spacing / 2;
	} else if (insertAt > 0) {
		QRect previous = containerLayout->itemAt(insertAt - 1)->widget()->geometry();
		QRect next = containerLayout->itemAt(insertAt)->widget()->geometry();
		yPos = (previous.bottom() + next.top()) / 2 + 1;
	} else {
		yPos = containerLayout->itemAt(0)->widget()->geometry().top() / 2;
	}
	QPoint topLeft = container->mapTo(this, QPoint(margins.left(), yPos - thickness / 2));
	dropIndicator->setGeometry(topLeft.x(), topLeft.y(), container->width() - (margins.left() + margins.right()), thickness);
	dropIndicator->raise();
	dropIndicator->setVisible(true);
}

int IndigoSequence::determineInsertPosition(const QPoint &pos) {
	// in the coordinates of the steps, which scroll and may have the header card above them
	int y = container->mapFrom(this, pos).y();
	int insertAt = containerLayout->count();
	for (int i = 0; i < containerLayout->count(); ++i) {
		if (y < containerLayout->itemAt(i)->widget()->geometry().center().y()) {
			insertAt = i;
			break;
		}
	}
	return insertAt;
}

int IndigoSequence::getIndexOfItem(IndigoSequenceItem* item) const {
	for (int i = 0; i < containerLayout->count(); ++i) {
		QWidget* widget = containerLayout->itemAt(i)->widget();
		if (widget == item) {
			return i;
		}
	}
	return -1;
}

void IndigoSequence::removeItem(IndigoSequenceItem* item) {
	for (int i = 0; i < containerLayout->count(); ++i) {
		QWidget* widget = containerLayout->itemAt(i)->widget();
		if (widget == item) {
			QLayoutItem* layoutItem = containerLayout->takeAt(i);
			delete layoutItem->widget();
			delete layoutItem;
			break;
		}
	}
	if (containerLayout->count() == 0) {
		// without steps the sequence starts again: the comments and the variable of a loaded script go
		m_sequence_variable = "sequence";
		m_constructor_comments.clear();
		m_start_comments.clear();
		m_end_comments.clear();
	}
	setIdle();
	notifyChanged();
}

void IndigoSequence::onNumericRangeChanged(const QString& type, int paramId, double min, double max) {
	for (IndigoSequenceItem* item : getItems()) {
		if (item->getType() == type) {
			item->updateNumericRange(paramId, min, max);
		}
		if (item->getType() == "repeat") {
			item->updateNestedNumericRanges(type, paramId, min, max);
		}
	}
}

void IndigoSequence::onNumericIncrementChanged(const QString& type, int paramId, double increment) {
	for (IndigoSequenceItem* item : getItems()) {
		if (item->getType() == type) {
			item->updateNumericIncrement(paramId, increment);
		}
		if (item->getType() == "repeat") {
			item->updateNestedNumericIncrements(type, paramId, increment);
		}
	}
}

void IndigoSequence::onComboOptionsChanged(const QString& type, int paramId, const QStringList& options) {
	for (IndigoSequenceItem* item : getItems()) {
		if (item->getType() == type) {
			item->updateComboOptions(paramId, options);
		}
		if (item->getType() == "repeat") {
			item->updateNestedComboOptions(type, paramId, options);
		}
	}
}

void IndigoSequence::viewFromFunctionCalls(const QVector<FunctionCall>& calls) {
	// Clear existing items
	while (containerLayout->count() > 0) {
		QLayoutItem* item = containerLayout->takeAt(0);
		if (item->widget()) {
			delete item->widget();
		}
		delete item;
	}
	sequenceNameEdit->setText("");
	m_sequence_variable = "sequence";
	m_constructor_comments.clear();
	m_start_comments.clear();
	m_end_comments.clear();

	if (calls.isEmpty()) return;

	auto cleanStringParameter = [](const QString& param) -> QString {
		// Skip cleaning if it's a number
		bool isNumber;
		param.toDouble(&isNumber);
		if (isNumber) return param;

		QString result = param;

		result.replace("\\'", "'");
		result.replace("\\\"", "\"");

		if (result.startsWith('"') && result.endsWith('"')) {
			result = result.mid(1, result.length() - 2);
		}
		return result;
	};

	for (const FunctionCall& call : calls) {
		if (call.functionName == "Sequence") {
			// the script keeps the name of its variable when it is made from the view again
			if (!call.objectName.isEmpty()) {
				m_sequence_variable = call.objectName;
			}
			m_constructor_comments = call.comments;
			sequenceNameEdit->setText(call.parameters.isEmpty() ? "" : cleanStringParameter(call.parameters[0]));
			continue;
		}
		if (call.functionName == "start") {
			m_start_comments = call.comments;
			continue;
		}
		if (call.functionName.isEmpty()) {
			// the comments at the end of the script
			m_end_comments = call.comments;
			continue;
		}

		IndigoSequenceItem* item = new IndigoSequenceItem(call.functionName, this);

		item->setOmitted(call.omitted);
		item->setComments(call.comments);

		const auto& widgetTypes = SequenceItemModel::instance().getWidgetTypes();
		if (widgetTypes.contains(call.functionName)) {
			const auto& widgetInfo = widgetTypes[call.functionName];
			for (int i = 0; i < call.parameters.size() && i < widgetInfo.parameters.size(); ++i) {
				const auto& paramInfo = widgetInfo.parameters[i];
				if (paramInfo.paramWidget == CheckBox) {
					bool checked = call.parameters[i].toLower() == "true";
					item->setParameter(i, checked);
				} else {
					QString cleanedParam = cleanStringParameter(call.parameters[i]);
					item->setParameter(i, cleanedParam);
				}
			}
			// an optional parameter left out of the call is not set
			for (int i = call.parameters.size(); i < widgetInfo.parameters.size(); ++i) {
				if (widgetInfo.parameters[i].optional) {
					item->setParameter(i, SequenceItemModel::instance().getNumericRange(call.functionName, i).first);
				}
			}
		}

		if (call.functionName == "repeat" && !call.nestedCalls.isEmpty()) {
			for (const FunctionCall& nestedCall : call.nestedCalls) {
				if (nestedCall.functionName.isEmpty()) {
					// the comments at the end of the repeat
					item->setEndComments(nestedCall.comments);
				} else if (nestedCall.functionName != "Sequence" && nestedCall.functionName != "start") {
					IndigoSequenceItem* nestedItem = new IndigoSequenceItem(nestedCall.functionName, item);

					nestedItem->setOmitted(nestedCall.omitted);
					nestedItem->setComments(nestedCall.comments);

					if (widgetTypes.contains(nestedCall.functionName)) {
						const auto& nestedWidgetInfo = widgetTypes[nestedCall.functionName];
						for (int i = 0; i < nestedCall.parameters.size() && i < nestedWidgetInfo.parameters.size(); ++i) {
							const auto& paramInfo = nestedWidgetInfo.parameters[i];
							if (paramInfo.paramWidget == CheckBox) {
								bool checked = nestedCall.parameters[i].toLower() == "true";
								nestedItem->setParameter(i, checked);
							} else {
								QString cleanedParam = cleanStringParameter(nestedCall.parameters[i]);
								nestedItem->setParameter(i, cleanedParam);
							}
						}
						for (int i = nestedCall.parameters.size(); i < nestedWidgetInfo.parameters.size(); ++i) {
							if (nestedWidgetInfo.parameters[i].optional) {
								nestedItem->setParameter(i, SequenceItemModel::instance().getNumericRange(nestedCall.functionName, i).first);
							}
						}
					}
					item->addItem(nestedItem);
				}
			}
		}

		addItem(item);
	}
	notifyChanged();
}

static FunctionCall callFromItem(const IndigoSequenceItem* item, const QString& objectName) {
	FunctionCall call;
	call.objectName = objectName;
	call.functionName = item->getType();
	call.omitted = item->isOmitted();
	call.parameters = item->scriptParameters();
	call.comments = item->comments();

	if (item->getType() == SC_REPEAT) {
		QVBoxLayout* repeatLayout = const_cast<IndigoSequenceItem*>(item)->getRepeatLayout();
		for (int j = 0; j < repeatLayout->count(); ++j) {
			IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
			if (nestedItem) {
				call.nestedCalls.append(callFromItem(nestedItem, objectName));
			}
		}
		if (!item->endComments().isEmpty()) {
			FunctionCall end;
			end.omitted = false;
			end.comments = item->endComments();
			call.nestedCalls.append(end);
		}
	}
	return call;
}

const QVector<FunctionCall> IndigoSequence::functionCallsFromView(const QString& name) const {
	QString objectName = name.isEmpty() ? m_sequence_variable : name;
	QVector<FunctionCall> calls;
	FunctionCall constructorCall;
	constructorCall.objectName = objectName;
	constructorCall.functionName = "Sequence";
	constructorCall.omitted = false; // Sequence constructor is never omitted

	if (m_taskMode) {
		constructorCall.parameters.append(TASK_SEQUENCE_NAME);
	} else {
		QString seqName = sequenceNameEdit->text().trimmed();
		if (!seqName.isEmpty()) {
			QString escapedSeqName = seqName.replace("\"", "\\\"");
			escapedSeqName.replace("'", "\\'");
			constructorCall.parameters.append("\"" + escapedSeqName + "\"");
		}
	}
	constructorCall.comments = m_constructor_comments;
	calls.append(constructorCall);

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (item) {
			calls.append(callFromItem(item, objectName));
		}
	}

	FunctionCall startCall;
	startCall.objectName = objectName;
	startCall.functionName = "start";
	startCall.omitted = false;
	startCall.comments = m_start_comments;
	calls.append(startCall);
	if (!m_end_comments.isEmpty()) {
		FunctionCall end;
		end.omitted = false;
		end.comments = m_end_comments;
		calls.append(end);
	}

	return calls;
}

void IndigoSequence::loadScriptToView(const QString& script) {
	IndigoSequenceParser parser;
	QStringList validationErrors;

	connect(&parser, &IndigoSequenceParser::validationError,
		[&validationErrors](const QString& error) {
			validationErrors.append(error);
		});

	QVector<FunctionCall> calls = parser.parse(script);

	if (parser.validateCalls(calls)) {
		viewFromFunctionCalls(calls);
	} else {
		QString errorMessage = tr("The sequence file contains the following errors:\n\n");
		errorMessage += validationErrors.join("\n");
		QMessageBox::critical(this, tr("Validation Error"), errorMessage);
	}
}

bool IndigoSequence::loadScriptExact(const QString& script, QString *error) {
	IndigoSequenceParser parser;
	QStringList validationErrors;
	connect(&parser, &IndigoSequenceParser::validationError, [&validationErrors](const QString& message) {
		validationErrors.append(message);
	});

	QVector<FunctionCall> calls = parser.parse(script);
	QString problem;
	if (!parser.unparsedCode().isEmpty()) {
		QString code = parser.unparsedCode().first().simplified();
		if (code.length() > 60) {
			code = code.left(57) + "...";
		}
		problem = QString("not a sequence step: %1").arg(code);
	} else if (!parser.validateCalls(calls)) {
		problem = validationErrors.join("; ");
	} else {
		viewFromFunctionCalls(calls);
		problem = IndigoSequenceParser::compareCalls(calls, parser.parse(makeScriptFromView()));
	}
	if (!problem.isEmpty()) {
		clear();
		if (error) {
			*error = problem;
		}
		return false;
	}
	return true;
}

void IndigoSequence::setTaskMode(bool taskMode) {
	m_taskMode = taskMode;
	sequenceNameEdit->setVisible(!taskMode);
	m_download_sequence_button->setVisible(!taskMode);
	m_load_sequence_button->setVisible(!taskMode);
	m_save_sequence_button->setVisible(!taskMode);
	// a task is edited on a page of the task editor: its tab pane is the frame of the list
	// and the hidden toolbar takes no space
	int margin = style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
	layout->setContentsMargins(taskMode ? QMargins() : QMargins(margin, margin, margin, margin));
	layout->setSpacing(taskMode ? 0 : -1);
	scrollArea->setFrameShape(taskMode ? QFrame::NoFrame : QFrame::StyledPanel);
}

void IndigoSequence::clear() {
	viewFromFunctionCalls(QVector<FunctionCall>());
}

QString IndigoSequence::makeScriptFromView() const {
	IndigoSequenceParser parser;
	QVector<FunctionCall> calls = functionCallsFromView();
	return parser.generate(calls);
}

void IndigoSequence::loadSequence() {
	QString homeDir = QDir::homePath();
	QString fileName = QFileDialog::getOpenFileName(this,
		tr("Load Sequence"),
		homeDir,
		tr("JavaScript Files (*.js);;All Files (*)"));

	if (fileName.isEmpty()) {
		return;
	}

	QFile file(fileName);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		QMessageBox::critical(this, tr("Error"), tr("Could not open file: %1").arg(file.errorString()));
		return;
	}

	QTextStream in(&file);
	QString script = in.readAll();
	file.close();

	loadScriptToView(script);
}

void IndigoSequence::saveSequence() {
	QString defaultFileName = sequenceNameEdit->text().trimmed();
	if (defaultFileName.isEmpty()) {
		defaultFileName = "untitled_sequence";
	}
	defaultFileName += ".js";

	QString homeDir = QDir::homePath();

	QString fileName = QFileDialog::getSaveFileName(this,
		tr("Save Sequence"),
		QDir(homeDir).filePath(defaultFileName),
		tr("JavaScript Files (*.js);;All Files (*)"));

	if (fileName.isEmpty()) {
		return;
	}

	QString script = makeScriptFromView();

	QFile file(fileName);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		QMessageBox::critical(this, tr("Error"), tr("Could not save file: %1").arg(file.errorString()));
		return;
	}

	QTextStream out(&file);
	out << script;
	file.close();
}

void IndigoSequence::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	placeOverlay();
}

/* the prompt of an empty sequence covers the steps, not the header card */
void IndigoSequence::placeOverlay() {
	QRect area = scrollArea->geometry();
	if (headerHolder->isVisibleTo(this)) {
		// the gap between the card and the prompt is the one between the steps
		int bottom = headerHolder->mapTo(this, QPoint(0, headerHolder->height())).y() + containerLayout->spacing();
		area.setTop(qMax(area.top(), bottom));
	}
	overlayPrompt->setGeometry(area);
}

bool IndigoSequence::eventFilter(QObject *object, QEvent *event) {
	if (object == headerHolder && (event->type() == QEvent::Resize || event->type() == QEvent::Move || event->type() == QEvent::Show || event->type() == QEvent::Hide)) {
		placeOverlay();
	}
	return QWidget::eventFilter(object, event);
}

void IndigoSequence::setHeaderCard(const QString& title, const QList<QPair<QString, QString>>& details, const QString& toolTip) {
	// one detail per line: the labels bold in a column, the values aligned after them
	QString rows;
	for (const auto& detail : details) {
		if (detail.second.isEmpty()) continue;
		rows += QString("<tr><td style=\"padding-right: 14px; color: #a8a8a8; font-weight: bold;\">%1</td><td>%2</td></tr>").arg(detail.first.toHtmlEscaped(), detail.second.toHtmlEscaped());
	}
	headerTitle->setText(title);
	headerDetails->setText(rows.isEmpty() ? QString() : "<table cellspacing=\"0\" cellpadding=\"1\">" + rows + "</table>");
	headerDetails->setVisible(!rows.isEmpty());
	headerHolder->setToolTip(toolTip);
	headerHolder->setVisible(true);
	placeOverlay();
}

void IndigoSequence::hideHeaderCard() {
	headerHolder->setVisible(false);
	placeOverlay();
}

void IndigoSequence::paintEvent(QPaintEvent *event) {
	QWidget::paintEvent(event);
	overlayPrompt->setVisible(containerLayout->count() == 0);
}

double IndigoSequence::totalExposure() const {
	double totalExposureTime = 0.0;

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item || item->isOmitted()) continue;

		if (item->getType() == SC_CAPTURE_BATCH) {
			int count = item->getParameter(0).toInt();
			double exposure = item->getParameter(1).toDouble();
			totalExposureTime += count * exposure;
		} else if (item->getType() == SC_REPEAT) {
			int repeatCount = item->getParameter(0).toInt();
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (!nestedItem || nestedItem->isOmitted()) continue;

				if (nestedItem->getType() == SC_CAPTURE_BATCH) {
					int count = nestedItem->getParameter(0).toInt();
					double exposure = nestedItem->getParameter(1).toDouble();
					totalExposureTime += repeatCount * count * exposure;
				}
			}
		}
	}

	return totalExposureTime;
}

void IndigoSequence::setEnabledState(bool enabled) {
	isEnabledState = enabled;

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* sequencerItem = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (sequencerItem) {
			emit sequencerItem->enable(enabled);
		}
	}

	m_download_sequence_button->setEnabled(enabled);
	m_load_sequence_button->setEnabled(enabled);
	sequenceNameEdit->setEnabled(enabled);
}

int IndigoSequence::getItemIndexByExecutedStep(int executedIndex) const {
	if (executedIndex < 0) {
		return -1;
	}

	int currentIndex = 0;        // Actual index in full sequence
	int executedCount = 0;       // Count of non-omitted items

	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item) {
			continue;
		}
		if (!item->isOmitted()) {
			if (executedCount == executedIndex) {
				return currentIndex;
			}
			executedCount++;
		}
		currentIndex++;

		if (item->getType() == "repeat") {
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (!nestedItem) {
					continue;
				}
				if (!nestedItem->isOmitted()) {
					if (executedCount == executedIndex) {
						return currentIndex;
					}
					executedCount++;
				}
				currentIndex++;
			}
		}
	}
	return -1;
}

/* once for the changes of an event, sent from the event loop; a step deleted with its button
   is taken out of its layout at once, the steps do not have it when the signal is sent */
void IndigoSequence::notifyChanged() {
	if (m_change_pending) {
		return;
	}
	m_change_pending = true;
	QTimer::singleShot(0, this, [this]() {
		m_change_pending = false;
		emit changed();
	});
}

void IndigoSequence::setIdle() {
	for (int i = 0; i < containerLayout->count(); ++i) {
		IndigoSequenceItem* item = qobject_cast<IndigoSequenceItem*>(containerLayout->itemAt(i)->widget());
		if (!item) continue;

		item->setIdle();
		if (item->getType() == "repeat") {
			QVBoxLayout* repeatLayout = item->getRepeatLayout();
			for (int j = 0; j < repeatLayout->count(); ++j) {
				IndigoSequenceItem* nestedItem = qobject_cast<IndigoSequenceItem*>(repeatLayout->itemAt(j)->widget());
				if (nestedItem) {
					nestedItem->setIdle();
				}
			}
		}
	}
}