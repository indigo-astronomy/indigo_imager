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

#ifndef _EXPOSUREPROGRESS_H
#define _EXPOSUREPROGRESS_H

#include <indigo/indigo_names.h>

/* The elapsed time of the exposure of a batch, from AGENT_IMAGER_STATS. The agent announces a new frame with nothing
   left of its exposure, before the exposure starts: this is its start, not its end. */
class ExposureProgress {
public:
	/* exposure: the time of one; remaining: what is left of it */
	double elapsed(int phase, int frame, double exposure, double remaining) {
		if (phase != INDIGO_IMAGER_PHASE_CAPTURING || frame != m_frame) m_started = false;
		m_frame = frame;
		if (remaining > 0) m_started = true;
		if (phase == INDIGO_IMAGER_PHASE_CAPTURING && !m_started) return 0;
		return exposure - remaining;
	}

private:
	int m_frame = -1;
	bool m_started = false;	// the exposure of the frame
};

#endif // _EXPOSUREPROGRESS_H
