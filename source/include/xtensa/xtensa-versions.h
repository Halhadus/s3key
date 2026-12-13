/* Modified for S3Key: local ESP32-S3 implementation. */
/*
   xtensa-versions.h -- definitions of Xtensa version and release numbers

   This file defines most Xtensa-related product versions and releases
   that exist so far.
   It also provides a bit of information about which ones are current.
   This file changes every release, as versions/releases get added.

*/
//   $Id: //depot/rel/Foxhill/dot.9/Xtensa/Software/misc/xtensa-versions.h.tpp#1 $

/*
   Copyright (c) 2006-2018 Tensilica Inc.

   Permission is hereby granted, free of charge, to any person obtaining
   a copy of this software and associated documentation files (the
   "Software"), to deal in the Software without restriction, including
   without limitation the rights to use, copy, modify, merge, publish,
   distribute, sublicense, and/or sell copies of the Software, and to
   permit persons to whom the Software is furnished to do so, subject to
   the following conditions:

   The above copyright notice and this permission notice shall be included
   in all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
   EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
   IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
   CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
   TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
   SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
*/

#ifndef XTENSA_VERSIONS_H
#define XTENSA_VERSIONS_H

/*
 *  NOTE:  A "release" is a collection of product versions
 *	made available at once (together) to customers.
 *	In the past, release and version names all matched in T####.# form,
 *	making the distinction irrelevant.
 *	Starting with the RA-2004.1 release, this is no longer the case.
 */

/* Hardware (Xtensa/Diamond processor) versions:  */
#define XTENSA_HWVERSION_RC_2009_0	230000	/* versions LX3.0.0, X8.0.0, MX1.0.0 */
#define XTENSA_HWVERSION_RE_2012_0	250000	/* versions LX5.0.0, X10.0.0, MX1.2.0 */
#define XTENSA_HWVERSION_RE_2013_2	250002	/* versions LX5.0.2, X10.0.2, MX1.2.2 */
#define XTENSA_HWVERSION_RF_2014_0	260000	/* versions LX6.0.0, X11.0.0, MX1.3.0 */
#define XTENSA_HWVERSION_RF_2015_2	260002	/* versions LX6.0.2, X11.0.2 */
#define XTENSA_HWVERSION_RG_2015_0	270000	/* versions LX7.0.0 */
#define XTENSA_HWVERSION_RG_2015_2	270002	/* versions LX7.0.2 */

/* Software (Xtensa Tools) versions:  */

/*  The current release:  */

/*  The product versions within the current release:  */
/*  For product licensing (not necessarily same as *_MAJORMID_NAME):  */

/*  Note:  there may be multiple hardware products in one release,
    and software can target older hardware, so the notion of
    "current" hardware versions is partially configuration dependent.
    For now, "current" hardware product version info is left out
    to avoid confusion.  */

#endif /*XTENSA_VERSIONS_H*/
