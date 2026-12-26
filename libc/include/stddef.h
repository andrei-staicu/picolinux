#pragma once
typedef unsigned int size_t; typedef int ptrdiff_t; typedef int wchar_t;
#define NULL ((void *)0)
#define offsetof(t, m) ((size_t)&((t *)0)->m)
