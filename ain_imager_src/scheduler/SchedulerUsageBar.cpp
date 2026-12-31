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

#include "SchedulerUsageBar.h"

#include <QPainter>
#include <QPainterPath>

double SchedulerUsage::usedPart() const {
	if (!allocated) return 0;
	return isExhausted() ? 1 : qBound(0.0, double(used) / total, 1.0);
}

double SchedulerUsage::plannedPart() const {
	if (!allocated || isExhausted()) return 0;
	return qBound(0.0, double(planned) / total, 1 - usedPart());
}

void SchedulerUsage::paint(QPainter *painter, const QRectF& rect) const {
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);
	QPainterPath shape;
	shape.addRoundedRect(rect, 2, 2);
	painter->fillPath(shape, isExhausted() ? exhaustedColor() : leftColor());
	if (!isExhausted()) {
		painter->setClipPath(shape);
		double used_width = usedPart() * rect.width(), planned_width = plannedPart() * rect.width();
		painter->fillRect(QRectF(rect.left(), rect.top(), used_width, rect.height()), usedColor());
		painter->fillRect(QRectF(rect.left() + used_width, rect.top(), planned_width, rect.height()), plannedColor());
	}
	painter->restore();
}
