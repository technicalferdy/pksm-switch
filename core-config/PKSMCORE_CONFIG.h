// PKSM-Core settings for the Switch port and its desktop preview.
#pragma once
#ifndef _PKSMCORE_LANG_FOLDER
#ifdef __SWITCH__
#define _PKSMCORE_LANG_FOLDER "romfs:/i18n/"
#else
#define _PKSMCORE_LANG_FOLDER "romfs/i18n/"
#endif
#endif
#ifndef _PKSMCORE_PERSONAL_FOLDER
#ifdef __SWITCH__
#define _PKSMCORE_PERSONAL_FOLDER "romfs:/personal/"
#else
#define _PKSMCORE_PERSONAL_FOLDER "romfs/personal/"
#endif
#endif
#if defined(__SWITCH__) && !defined(_PKSMCORE_GETLINE_FUNC)
#define _PKSMCORE_GETLINE_FUNC __getline // the name devkitA64 gives getline
#endif
