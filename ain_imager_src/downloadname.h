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

// The names the Imager Agent lists for download are relative to its folder and may have
// subfolders, "M31/IMG_idx001_<md5>.fits". They come from the server, so a name that could
// point outside the local folder is refused. Needs QtCore only.

#ifndef _DOWNLOAD_NAME_H
#define _DOWNLOAD_NAME_H

#include <QString>
#include <QStringList>
#include <QRegularExpression>

// the Imager Agent lists 4 folder levels
#define DOWNLOAD_NAME_MAX_DEPTH 4

// the file name without its folders, '/' and '\' both separate them
static inline QString download_base_name(const QString &remote) {
	int pos = qMax(remote.lastIndexOf('/'), remote.lastIndexOf('\\'));
	return remote.mid(pos + 1);
}

// the hash of AIN in a file name, the text between the last '_' and the next '.' of the base name
static inline QString download_name_hash(const QString &remote) {
	QString last = download_base_name(remote).split("_").last();
	return last.split(".").first();
}

// splits a name listed for download into its subfolder ("a/b" or empty) and its base name,
// false for an empty or absolute name, an empty, "." or ".." folder, a drive letter or a
// control character, and more folder levels than the Imager Agent lists
static inline bool split_download_name(const QString &remote, QString &subdir, QString &base) {
	subdir.clear();
	base.clear();
	if (remote.isEmpty() || remote.startsWith('/') || remote.startsWith('\\'))
		return false;
	QStringList segments = remote.split(QRegularExpression("[/\\\\]"));
	if (segments.size() - 1 > DOWNLOAD_NAME_MAX_DEPTH)
		return false;
	for (const QString &segment : segments) {
		// Windows drops trailing dots and spaces, so ". ." is ".." there
		bool dots_only = true;
		for (const QChar c : segment) {
			if (c == ':' || c.unicode() < 0x20 || c.unicode() == 0x7f)
				return false;
			if (c != '.' && c != ' ')
				dots_only = false;
		}
		if (dots_only)
			return false;
	}
	base = segments.takeLast();
	subdir = segments.join("/");
	return true;
}

// the format of a downloaded file is appended to the local name, anything but ".ext" is ".bin"
static inline QString download_format(const QString &format) {
	static const QRegularExpression re("^\\.[A-Za-z0-9]{1,10}$");
	return re.match(format).hasMatch() ? format : QString(".bin");
}

#endif // _DOWNLOAD_NAME_H
