/* Copyright 2026 Alex Garcia
 * SPDX-License-Identifier: Apache-2.0
 * PitayaSetup: on the first start of a newly installed macOS it puts job.sh onto the data volume as /private/var/install/deferred_install, which launchd runs before anything graphical. The job installs what a package on the FAT partition brings.
 * At most three times, until it has succeeded once; after that it does nothing. Each number once: it is 1, or what the boot loader has put into the device tree, /chosen, pitaya-setup (32 bits). A new number has the job run once more.
 * For developers the boot argument pitaya_setup=<n> goes before both, and 0 switches it off. The job that is done writes its number into macOS's settings, as pitaya-setup-<the first 8 letters of its volume group>.
 * It does so while launchd's `mount -P 2` still runs, about half a second before launchd looks for the job. First a mark, /private/var/db/.io.xcr.PitayaSetup with "<n> started <try>", then the job: without the mark there is no job, so nothing runs for ever.
 * The start in which macOS fills its empty data volume goes through Apple's small system first, for minutes, and then into macOS: the job is placed there in the same start, after that change.
 * Only on the data volume that belongs to the root volume, never in a Recovery or in the installer's own starts; never over a file of somebody else's. */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IODeviceTreeSupport.h>
#include <kern/clock.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/kauth.h>
#include <sys/mount.h>
#include <sys/proc.h>
#include <sys/uio.h>
#include <sys/vnode.h>
#include <pexpert/pexpert.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
static constexpr char kJob[] = {
#embed "job.sh"
	, 0 };
#pragma clang diagnostic pop
/* place() puts only these two lines there to clear away a job that never ran */
static constexpr char kFirst[] = "#!/bin/bash\nrm -f /private/var/install/deferred_install\n";
static constexpr bool
begins(const char *text, const char *with)
{
	while (*with != 0 && *text == *with) {
		text++, with++;
	}
	return *with == 0;
}
static_assert(begins(kJob, kFirst), "job.sh has to begin with the two lines of kFirst");
static_assert(sizeof(kJob) < 16384, "job.sh is too large");

#define DATA "/System/Volumes/Data"
enum { kTries = 3, kWait = 7200, kSilent = 30, kMarkSize = 128 };             /* kWait: s. The small system may stand before macOS for as long as somebody types no password */
/* kOldMark: of PiSetup, as this was called before. A macOS that it has set up is not set up again */
static const char kMark[] = DATA "/private/var/db/.io.xcr.PitayaSetup", kOldMark[] = DATA "/private/var/db/.io.xcr.PiSetup", kPlace[] = DATA "/private/var/install/deferred_install";

/* The number n of /dev/disk<n>s... a volume is mounted from; -1: none */
static int
disk(vnode_t v)
{
	const char *d = vfs_statfs(vnode_mount(v))->f_mntfromname;
	int n = -1;
	while (*d != 0 && strncmp(d, "/dev/disk", 9) != 0) {            /* a snapshot's has its name and an @ in front */
		d++;
	}
	for (d += *d != 0 ? 9 : 0; *d >= '0' && *d <= '9' && n < 10000; d++) {
		n = (n < 0 ? 0 : n) * 10 + *d - '0';
	}
	return n;
}

static bool
ready(vfs_context_t context)
{
	vnode_t root = vfs_rootvnode(), data = nullptr;
	if (root == nullptr) {
		return false;
	}
	bool good = false;
	if (vnode_lookup(DATA, 0, &data, context) == 0) {
		good = vnode_isvroot(data) && !vnode_vfsisrdonly(data) && disk(root) >= 0 && disk(root) == disk(data);
		vnode_put(data);
	}
	vnode_put(root);
	return good;
}

static int
put(const char *path, const char *text, int size, int flags, int mode, vfs_context_t context)
{
	vnode_t v = nullptr;
	int left = 0, e = vnode_open(path, O_CREAT | O_NOFOLLOW | FREAD | FWRITE | flags, 0600, 0, &v, context);
	if (e != 0) {
		return e;
	}
	e = vn_rdwr(UIO_WRITE, v, (caddr_t)(uintptr_t)text, size, 0, UIO_SYSSPACE, IO_NOAUTH | IO_SYNC, vfs_context_ucred(context), &left, vfs_context_proc(context));
	if (e == 0 && left != 0) {
		e = ENOSPC;
	}
	if (e == 0) {
		e = VNOP_FSYNC(v, MNT_WAIT, context);
	}
	if (e == 0) {                                           /* only a whole file gets its mode: launchd must not run half of one */
		struct vnode_attr a;
		VATTR_INIT(&a);
		VATTR_SET(&a, va_mode, (mode_t)mode);
		e = vnode_setattr(v, &a, context);
	}
	int c = vnode_close(v, FWRITE | FREAD, context);
	return e != 0 ? e : c;
}

enum { kNothing, kOurs, kAnothers };

/* What stands in launchd's place: a job of ours that an earlier start put there and that never ran, perhaps only the first part of it (a power cut), or somebody else's */
static int
found(vfs_context_t context)
{
	vnode_t v = nullptr;
	char piece[256];
	int e = vnode_open(kPlace, FREAD | O_NOFOLLOW, 0, 0, &v, context), at = 0, got = 1;
	if (e != 0) {
		return e == ENOENT ? kNothing : kAnothers;
	}
	while (e == 0 && got > 0) {
		int left = 0;
		e = vn_rdwr(UIO_READ, v, piece, sizeof(piece), at, UIO_SYSSPACE, IO_NOAUTH, vfs_context_ucred(context), &left, vfs_context_proc(context));
		got = (int)sizeof(piece) - left;
		if (e == 0 && (at + got > (int)sizeof(kJob) - 1 || memcmp(piece, kJob + at, (size_t)got) != 0)) {
			e = EEXIST;
		}
		at += got;
	}
	vnode_close(v, FREAD, context);
	return e == 0 ? kOurs : kAnothers;
}

/* The number at the start of *c, which then points behind it */
static int
number(const char **c)
{
	int n = 0;
	for (; **c >= '0' && **c <= '9' && n < 100000; ++*c) {
		n = n * 10 + **c - '0';
	}
	return n;
}

/* The text of a mark, with a zero behind it: 0, ENOENT if there is none, or why it cannot be read */
static int
marked(const char *path, char mark[kMarkSize + 1], vfs_context_t context)
{
	vnode_t v = nullptr;
	int left = 0, e = vnode_open(path, FREAD | O_NOFOLLOW, 0, 0, &v, context);
	memset(mark, 0, kMarkSize + 1);
	if (e == 0) {
		e = vn_rdwr(UIO_READ, v, mark, kMarkSize, 0, UIO_SYSSPACE, IO_NOAUTH, vfs_context_ucred(context), &left, vfs_context_proc(context));
		vnode_close(v, FREAD, context);
	}
	return e;
}

/* The first 8 letters of this macOS's volume group, as the boot loader has handed it over. The settings are the machine's, and another macOS may be on it */
static bool
volumeGroup(char first[8])
{
	IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
	OSData *group = chosen != nullptr ? OSDynamicCast(OSData, chosen->getProperty("apfs-preboot-uuid")) : nullptr;
	bool good = group != nullptr && group->getLength() >= 8;
	for (int i = 0; good && i < 8; i++) {
		const char c = ((const char *)group->getBytesNoCopy())[i];
		good = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
		first[i] = c;
	}
	OSSafeReleaseNULL(chosen);
	return good;
}

/* The job is done, and the settings should say so (job.sh, told): if they do not, because they were lost or did not take it, they are told once more */
static void
remember(int n)
{
	char want[8] = {}, name[] = "pitaya-setup-........";
	const unsigned length = (unsigned)snprintf(want, sizeof(want), "%d", n);
	if (!volumeGroup(name + sizeof(name) - 9)) {
		return;
	}
	OSDictionary *match = IOService::serviceMatching("IODTNVRAM");
	IOService *settings = match != nullptr ? IOService::waitForMatchingService(match, 60ull * 1000000000) : nullptr;
	OSSafeReleaseNULL(match);
	if (settings == nullptr) {
		return;
	}
	OSObject *found = settings->copyProperty(name);       /* not getProperty: that one lets go of it before we have looked */
	OSData *has = OSDynamicCast(OSData, found);
	if (has == nullptr || has->getLength() != length || memcmp(has->getBytesNoCopy(), want, length) != 0) {
		OSData *data = OSData::withBytes(want, length);
		const bool good = data != nullptr && settings->setProperty(name, data);
		OSSafeReleaseNULL(data);
		IOLog("PitayaSetup: the settings %s %s=%d once more\n", good ? "were told" : "did NOT take", name, n);
	}
	OSSafeReleaseNULL(found);
	OSSafeReleaseNULL(settings);
}

/* The data volume is there: what the mark says, and what is to be done */
static void
place(int n, int waited, vfs_context_t context)
{
	char mark[kMarkSize + 1];
	int tries = 0, e = marked(kOldMark, mark, context);
	const char *old = mark;
	if (n == 1 && e == 0 && number(&old) > 0 && strncmp(old, " done", 5) == 0) {
		IOLog("PitayaSetup: PiSetup was here already: nothing to do\n");
		return;
	}
	e = marked(kMark, mark, context);
	if (e != 0 && e != ENOENT) {
		IOLog("PitayaSetup: its mark cannot be read (%d): nothing done\n", e);
		return;
	}
	const char *c = mark;
	const int before = number(&c);
	if (before > n || (before == n && strncmp(c, " done", 5) == 0)) {
		IOLog("PitayaSetup: %d was here already: nothing to do\n", before);
		if (before == n) {
			remember(n);
		}
		return;
	}
	if (before == n) {                                      /* "<n> started <try>" or "<n> failed <try>: ..."; without a number, as an older one wrote it: one */
		for (c += *c == ' '; *c > ' '; c++) {
		}
		c += *c == ' ';
		tries = number(&c);
		tries = tries > 0 ? tries : 1;
	}
	const int there = found(context);
	if (there == kAnothers) {
		IOLog("PitayaSetup: another deferred_install is there: nothing done\n");
		return;
	}
	if (tries >= kTries) {
		if (there == kOurs) {                               /* its first two lines are a job that only takes itself away */
			e = put(kPlace, kFirst, (int)sizeof(kFirst) - 1, O_TRUNC, 0755, context);
			IOLog("PitayaSetup: a job that never ran is cleared away (%d); the machine restarts once for it\n", e);
		}
		IOLog("PitayaSetup: %d did not succeed in %d tries: macOS goes on WITHOUT what the package brings\n", n, tries);
		return;
	}
	memset(mark, ' ', kMarkSize);                           /* always the same length, over the old one: after a power cut it is one or the other, never half of one */
	mark[snprintf(mark, kMarkSize, "%d started %d", n, tries + 1)] = ' ';
	mark[kMarkSize - 1] = '\n';
	if ((e = put(kMark, mark, kMarkSize, 0, 0644, context)) != 0) {
		IOLog("PitayaSetup: no mark (%d): nothing done\n", e);
		return;
	}
	e = put(kPlace, kJob, (int)sizeof(kJob) - 1, there == kOurs ? O_TRUNC : O_EXCL, 0755, context);
	uint64_t now = 0;                                       /* to compare with launchd's own lines: how near it was */
	clock_get_uptime(&now);
	absolutetime_to_nanoseconds(now, &now);
	IOLog("PitayaSetup: job %d %s (%d), try %d of %d, at %llu.%03llu s, looked %d times\n", n, e == 0 ? "is in its place" : "could NOT be written", e, tries + 1, kTries, now / 1000000000, now / 1000000 % 1000, waited + 1);
}

static void
work(void *argument, wait_result_t)
{
	vfs_context_t context = vfs_context_create(nullptr);
	OSDictionary *match = IOService::resourceMatching("IOBSD");
	IOService *bsd = match ? IOService::waitForMatchingService(match) : nullptr;
	OSSafeReleaseNULL(match);
	OSSafeReleaseNULL(bsd);
	int waited = 0;
	while (!ready(context) && waited < kWait * 50) {
		IOSleep(20);
		if (++waited == kSilent * 50) {                 /* else its silence looks like a fault: an everyday start has the volume long before */
			IOLog("PitayaSetup: waits for the data volume. After an installation macOS fills it first, for some minutes\n");
		}
	}
	if (waited >= kWait * 50) {
		IOLog("PitayaSetup: no data volume of the root volume in %d s\n", kWait);
	} else {
		place((int)(uintptr_t)argument, waited, context);
	}
	vfs_context_rele(context);
	thread_terminate(current_thread());
}

/* Whether this start is one of an installed macOS. Recovery and the installer have the same drivers, and nothing is to be done there */
static bool
isMacOS()
{
	int is = 0;
	if (PE_parse_boot_argn("-restore", &is, sizeof(is)) || PE_parse_boot_argn("-post-upgrade", &is, sizeof(is))) {
		return false;
	}
	static const char recovery[] = "recoveryos";
	IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
	OSData *kind = chosen != nullptr ? OSDynamicCast(OSData, chosen->getProperty("osenvironment")) : nullptr;
	const bool isRecovery = kind != nullptr && kind->getLength() >= sizeof(recovery) - 1 && memcmp(kind->getBytesNoCopy(), recovery, sizeof(recovery) - 1) == 0;
	OSSafeReleaseNULL(chosen);
	return !isRecovery;
}

/* The number of the job that this system was made with; 1 if the tree has none, or nothing that could be one */
static int
numberInTree()
{
	uint32_t n = 0;
	IORegistryEntry *chosen = IORegistryEntry::fromPath("/chosen", gIODTPlane);
	OSData *given = chosen != nullptr ? OSDynamicCast(OSData, chosen->getProperty("pitaya-setup")) : nullptr;
	if (given != nullptr && given->getLength() == sizeof(n)) {
		memcpy(&n, given->getBytesNoCopy(), sizeof(n));
	}
	OSSafeReleaseNULL(chosen);
	return n >= 1 && n <= 99999 ? (int)n : 1;
}

class PitayaSetup : public IOService
{
	OSDeclareDefaultStructors(PitayaSetup)
public:
	bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};
OSDefineMetaClassAndStructors(PitayaSetup, IOService)

bool
PitayaSetup::start(IOService *provider)
{
	int n = numberInTree();
	thread_t t = nullptr;
	PE_parse_boot_argn("pitaya_setup", &n, sizeof(n));
	if (n < 1 || n > 99999 || !isMacOS() || !IOService::start(provider)) {
		return false;
	}
	if (kernel_thread_start(work, (void *)(uintptr_t)n, &t) != KERN_SUCCESS) {
		return false;
	}
	thread_deallocate(t);
	return true;
}
