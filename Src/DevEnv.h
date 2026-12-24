// The PONMI_... environment variables (logs, made-up inputs and other test aids) count in the developer's builds only (PONMI=1).
#ifndef INCLUDED_DEVENV_H
#define INCLUDED_DEVENV_H
#include <cstdlib>
#ifdef PONMI_DEV
#define DevEnv(name) getenv(name)
#else
#define DevEnv(name) ((const char *) nullptr)
#endif
#endif
