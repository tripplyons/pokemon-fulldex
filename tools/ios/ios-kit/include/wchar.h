/* FullDex, Put On My iPhone (native DS): wchar.h (no Apple SDK): declarations only. */
#pragma once
#include <stddef.h>
#include <stdarg.h>
typedef int wint_t;
#include <sys/_types/_mbstate_t.h>
size_t wcslen(const wchar_t *);
wchar_t *wcscpy(wchar_t *__restrict, const wchar_t *__restrict);
int wcscmp(const wchar_t *, const wchar_t *);
