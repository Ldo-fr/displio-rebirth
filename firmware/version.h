/*
 * Firmware version string, shown on the E-Ink boot screen and in GET /status.
 * Set by the Makefile from the git tag (or by the release workflow).
 */
#ifndef VERSION_H
#define VERSION_H

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

/* 24 chars keep "FW V<version> - USB READY" on one 264 px line and /status within its buffer. */
_Static_assert(sizeof(FW_VERSION) <= 25, "FW_VERSION must be at most 24 characters");

#endif
