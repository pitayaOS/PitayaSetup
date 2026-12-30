/* Copyright 2026 Alex Garcia
 * SPDX-License-Identifier: Apache-2.0
 * place.cpp: PitayaSetup.cpp's decisions on the Mac, without a kernel: its calls for files go to files below a folder. run.sh builds and runs it */
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <cerrno>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <type_traits>
#undef FREAD
#undef FWRITE
static std::string base, told;
static int fail_write = -1;                                      /* so many bytes, then no more room */
typedef struct { int fd; } *vnode_t; typedef void *vfs_context_t; typedef int wait_result_t; typedef void *thread_t;
struct vnode_attr { mode_t va_mode; };
struct vfsstatfs { char f_mntfromname[64]; };
#define FREAD 1
#define FWRITE 2
#define UIO_READ 0
#define UIO_WRITE 1
#define UIO_SYSSPACE 0
#define IO_NOAUTH 0
#define IO_SYNC 0
#define MNT_WAIT 0
#define VATTR_INIT(a) memset(a, 0, sizeof *(a))
#define VATTR_SET(a, f, v) (a)->f = (v)
#define KERN_SUCCESS 0
#define APPLE_KEXT_OVERRIDE override
#define OSDeclareDefaultStructors(c)
#define OSDefineMetaClassAndStructors(c, s)
#define OSSafeReleaseNULL(p) (void)(p)
static std::string settings, asked; static int written; static bool noSettings, deafSettings;            /* macOS's settings: the one that counts here */
struct OSData { std::string own, *of = &own; size_t getLength() { return of->size(); } const void *getBytesNoCopy() { return of->data(); } static OSData *withBytes(const void *b, unsigned n) { static OSData d; d.own.assign((const char *)b, n); d.of = &d.own; return &d; } };
typedef OSData OSObject; struct OSDictionary {}; struct IOService { virtual ~IOService() {} static OSDictionary *serviceMatching(const char *) { static OSDictionary d; return &d; } static IOService *waitForMatchingService(OSDictionary *, uint64_t) { static IOService s; return noSettings ? nullptr : &s; }
	OSData *copyProperty(const char *n) { asked = n; static OSData d; d.of = &settings; return settings.empty() ? nullptr : &d; } bool setProperty(const char *n, OSData *d) { asked = n; if (deafSettings) return false; settings = *d->of; written++; return true; } virtual bool start(IOService *) { return true; } static OSDictionary *resourceMatching(const char *) { return nullptr; } static IOService *waitForMatchingService(OSDictionary *) { return nullptr; } };
static void IOLog(const char *f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); told += b; }
static void IOSleep(int) {}
static int vnode_open(const char *p, int flags, int mode, int, vnode_t *v, vfs_context_t) { int f = (flags & 3) == 3 ? O_RDWR : (flags & 2) ? O_WRONLY : O_RDONLY; f |= flags & (O_CREAT | O_EXCL | O_TRUNC | O_NOFOLLOW); int d = open((base + p).c_str(), f, mode); if (d < 0) return errno; *v = new std::remove_pointer<vnode_t>::type{d}; return 0; }
static int vnode_close(vnode_t v, int, vfs_context_t) { close(v->fd); delete v; return 0; }
static int vn_rdwr(int w, vnode_t v, char *b, int n, off_t at, int, int, void *, int *left, void *) { int m = w && fail_write >= 0 && fail_write < n ? fail_write : n; ssize_t r = w ? pwrite(v->fd, b, (size_t)m, at) : pread(v->fd, b, (size_t)m, at); if (r < 0) return errno; *left = n - (int)r; return 0; }
static int VNOP_FSYNC(vnode_t, int, vfs_context_t) { return 0; }
static int vnode_setattr(vnode_t v, vnode_attr *a, vfs_context_t) { return fchmod(v->fd, a->va_mode) ? errno : 0; }
static void *vfs_context_ucred(vfs_context_t) { return nullptr; } static void *vfs_context_proc(vfs_context_t) { return nullptr; }
static vfs_context_t vfs_context_create(void *) { return nullptr; } static void vfs_context_rele(vfs_context_t) {}
static struct { bool there, volume, readonly; vfsstatfs root, data; } volumes; static std::remove_pointer<vnode_t>::type root_node { -1 }, data_node { -2 };      /* what ready() sees */
static vnode_t vfs_rootvnode() { return &root_node; } static int vnode_lookup(const char *, int, vnode_t *v, vfs_context_t) { *v = &data_node; return volumes.there ? 0 : ENOENT; } static int vnode_put(vnode_t) { return 0; }
static int vnode_isvroot(vnode_t) { return volumes.volume; } static int vnode_vfsisrdonly(vnode_t) { return volumes.readonly; } static void *vnode_mount(vnode_t v) { return v == &root_node ? &volumes.root : &volumes.data; } static vfsstatfs *vfs_statfs(void *m) { return (vfsstatfs *)m; }
static void clock_get_uptime(uint64_t *t) { *t = 19012000000; } static void absolutetime_to_nanoseconds(uint64_t a, uint64_t *n) { *n = a; }
static std::string words;                                        /* the boot arguments */
static bool PE_parse_boot_argn(const char *name, void *to, int) { size_t at = (" " + words + " ").find(std::string(" ") + name + (name[0] == '-' ? " " : "=")); if (at == std::string::npos) return false; *(int *)to = name[0] == '-' ? 1 : atoi(words.c_str() + at + strlen(name) + 1); return true; }
static std::string environment, setup, group = std::string("40E54394-A22A-48A9-8861-08BCCE97729A", 37);
static const void *gIODTPlane; struct IORegistryEntry { OSData data { {}, &environment }, job { {}, &setup }, volumes { {}, &group }; static IORegistryEntry *fromPath(const char *, const void *) { static IORegistryEntry e; return &e; } OSData *getProperty(const char *name) { OSData *d = strcmp(name, "pitaya-setup") == 0 ? &job : strcmp(name, "apfs-preboot-uuid") == 0 ? &volumes : &data; return d->of->empty() ? nullptr : d; } };
#define OSDynamicCast(t, p) (p)
static int begun; static int kernel_thread_start(void (*)(void *, wait_result_t), void *n, thread_t *) { begun = (int)(uintptr_t)n; return 0; } static void thread_deallocate(thread_t) {} static void thread_terminate(thread_t) {} static thread_t current_thread() { return nullptr; }
#include "PitayaSetup.inc"
static std::string text(const char *p) { FILE *f = fopen((base + p).c_str(), "r"); if (!f) return "-"; std::string s; int c; while ((c = getc(f)) != EOF) s += (char)c; fclose(f); while (!s.empty() && (s.back() == ' ' || s.back() == '\n')) s.pop_back(); return s; }
static void write(const char *p, const std::string &s) { FILE *f = fopen((base + p).c_str(), "w"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static int bad;
static void is(const char *what, const std::string &a, const std::string &b) { if (a == b) printf("right: %s\n", what); else { printf("WRONG: %s: '%s', not '%s'\n", what, a.c_str(), b.c_str()); bad++; } }
static std::string job() { std::string s = text(kPlace); std::string whole(kJob); while (whole.back() == '\n' || whole.back() == ' ') whole.pop_back(); return s == "-" ? "none" : s == whole ? "whole" : s == "#!/bin/bash\nrm -f /private/var/install/deferred_install" ? "only away" : "another"; }
static void go(int n) { told.clear(); place(n, 100, nullptr); }
static void none() { unlink((base + kPlace).c_str()); }
int main(int, char **v)
{
	base = v[1];
	go(1); is("no mark: the first try", text(kMark) + "|" + job(), "1 started 1|whole");
	struct stat s; stat((base + kPlace).c_str(), &s); is("launchd may run it", std::to_string(s.st_mode & 0777), std::to_string(0755)); stat((base + kMark).c_str(), &s); is("the mark's length", std::to_string(s.st_size), "128");
	go(1); is("the job never ran: the second try", text(kMark) + "|" + job(), "1 started 2|whole");
	none(); write(kMark, "1 failed 2: the package is damaged\n"); go(1); is("after a failure: the third", text(kMark) + "|" + job(), "1 started 3|whole");
	none(); write(kMark, "1 failed 3: x\n"); go(1); is("no fourth", text(kMark) + "|" + job(), "1 failed 3: x|none"); is("and it says so", told.find("did not succeed in 3 tries") != std::string::npos ? "yes" : told, "yes");
	write(kMark, "1 started 3\n"); write(kPlace, kJob); go(1); is("a third job that never ran is only cleared away", job(), "only away");
	none(); write(kMark, "1 done: V3D 62\n"); go(1); is("done: nothing", text(kMark) + "|" + job(), "1 done: V3D 62|none");
	struct { const char *what, *had, *want; int n; bool none, deaf; } notes[] = { { "done, and the settings say so: not written", "1", "1|0", 1, false, false }, { "done, but the settings lost it", "", "1|1", 1, false, false }, { "done, and the settings have an older number", "11", "1|1", 1, false, false },
		{ "no settings at all", "", "|0", 1, true, false }, { "settings that take nothing", "", "|0", 1, false, true } };
	for (auto &v : notes) { settings = v.had; written = 0; noSettings = v.none; deafSettings = v.deaf; go(v.n); is(v.what, settings + "|" + std::to_string(written), v.want); }
	is("which it tells", told.find("did NOT take pitaya-setup-40E54394=1") != std::string::npos ? "yes" : told, "yes"); noSettings = deafSettings = false; settings = ""; written = 0;
	is("under the name of this macOS", asked, "pitaya-setup-40E54394");
	for (auto &g : { std::string(), std::string("40E5439", 7), std::string("40E5439-A22A"), std::string("loader/x/0x25"), std::string(37, 0) }) { const std::string before = group; group = g; go(1); is("no name of a macOS: the settings hear nothing", std::to_string(written), "0"); group = before; }
	go(2); is("a higher number: from the beginning", text(kMark) + "|" + job(), "2 started 1|whole");
	none(); write(kMark, "2 done: x\n"); go(1); is("a lower number: nothing", text(kMark) + "|" + job(), "2 done: x|none"); is("before a job is done, and for a lower number, the settings hear nothing", std::to_string(written), "0");
	write(kMark, "1 started\n"); go(1); is("an older one's mark counts as one try", text(kMark) + "|" + job(), "1 started 2|whole");
	unlink((base + kMark).c_str()); write(kPlace, "#!/bin/bash\necho Apple\n"); go(1); is("somebody else's job stays", text(kMark) + "|" + job(), "-|another");
	write(kPlace, std::string(kJob).substr(0, 700)); go(1); is("half of our own is made whole", text(kMark) + "|" + job(), "1 started 1|whole");
	none(); unlink((base + kMark).c_str()); symlink("/etc/hosts", (base + kMark).c_str()); go(1); is("a link in place of the mark: nothing", job(), "none"); unlink((base + kMark).c_str());
	write(kMark, "2 done: V3D 62 (361bb7b), HEVC-14, Pi Settings 0.1 1e2bfe9\n"); go(3); is("an older mark and a higher number", text(kMark) + "|" + job(), "3 started 1|whole");
	none(); unlink((base + kMark).c_str()); fail_write = 40; go(1); is("no room for the mark: no job", job(), "none"); fail_write = -1;
	/* launchd runs whatever may be run there: a job that is not whole must not be one */
	umask(0); unlink((base + kMark).c_str()); fail_write = kMarkSize; go(1); stat((base + kPlace).c_str(), &s); is("no room for the job: half of it cannot be run", std::to_string(s.st_mode & 0111), "0"); fail_write = -1; none(); umask(022);
	unlink((base + kMark).c_str()); go(1); is("the time stands in the log", told.find(", at 19.012 s, looked 101 times") != std::string::npos ? "yes" : told, "yes"); none(); unlink((base + kMark).c_str());
	struct { const char *what; bool there, volume, readonly; const char *root, *data, *want; } seen[] = { { "the data volume of the root volume", true, true, false, "com.apple.os.update-A@/dev/disk3s1", "/dev/disk3s5", "yes" }, { "not there yet", false, true, false, "/dev/disk3s1s1", "/dev/disk3s5", "no" },
		{ "only the empty folder", true, false, false, "/dev/disk3s1s1", "/dev/disk3s1", "no" }, { "only for reading", true, true, true, "/dev/disk3s1s1", "/dev/disk3s5", "no" }, { "of another container", true, true, false, "/dev/disk3s1s1", "/dev/disk31s5", "no" }, { "no disk at all", true, true, false, "devfs", "devfs", "no" } };
	for (auto &v : seen) { volumes.there = v.there; volumes.volume = v.volume; volumes.readonly = v.readonly; strcpy(volumes.root.f_mntfromname, v.root); strcpy(volumes.data.f_mntfromname, v.data); is(v.what, ready(nullptr) ? "yes" : "no", v.want); }
	write(kOldMark, "2 done: V3D 62 (361bb7b)\n"); go(1); is("PiSetup was there: nothing", text(kMark) + "|" + job(), "-|none"); go(2); is("PiSetup was there, but a developer asks for it", text(kMark) + "|" + job(), "2 started 1|whole");
	none(); unlink((base + kMark).c_str()); write(kOldMark, "1 failed 3: x\n"); go(1); is("PiSetup had failed: anew", text(kMark) + "|" + job(), "1 started 1|whole"); none(); unlink((base + kOldMark).c_str());
	struct { std::string what, words, environment; int number; } starts[] = { { "an everyday start, without a word", "", "", 1 }, { "with an empty environment", "-v", std::string(32, 0), 1 }, { "switched off", "pitaya_setup=0", "", 0 }, { "once more", "a=1 pitaya_setup=3", "", 3 },
		{ "Recovery", "", "recoveryos", 0 }, { "the installer's second stage", "-restore rd=md0", "", 0 }, { "the first start behind it", "-bsdmgroot-ramdisk -post-upgrade", "", 0 } };
	for (auto &s : starts) { begun = 0; words = s.words; environment = s.environment; PitayaSetup kext; kext.start(nullptr); is(s.what.c_str(), std::to_string(begun), std::to_string(s.number)); }
	/* The number in the tree; a word goes before it, and Recovery has nothing to do whatever it says */
	struct { std::string what, tree, words, environment; int number; } trees[] = { { "the tree's number", std::string("\2\0\0\0", 4), "", "", 2 }, { "the largest", std::string("\x9f\x86\1\0", 4), "", "", 99999 }, { "one too large", std::string("\xa0\x86\1\0", 4), "", "", 1 },
		{ "zero in the tree", std::string(4, 0), "", "", 1 }, { "too short", std::string("\2\0", 2), "", "", 1 }, { "too long", std::string("\2\0\0\0\0\0\0\0", 8), "", "", 1 }, { "all bits", std::string(4, '\xff'), "", "", 1 },
		{ "a word goes before the tree", std::string("\2\0\0\0", 4), "pitaya_setup=5", "", 5 }, { "off, whatever the tree says", std::string("\2\0\0\0", 4), "pitaya_setup=0", "", 0 }, { "Recovery with a number", std::string("\2\0\0\0", 4), "", "recoveryos", 0 } };
	for (auto &s : trees) { begun = 0; words = s.words; environment = s.environment; setup = s.tree; PitayaSetup kext; kext.start(nullptr); is(s.what.c_str(), std::to_string(begun), std::to_string(s.number)); }
	setup = environment = words = "";
	puts(bad ? "NOT RIGHT" : "ALL RIGHT"); return bad != 0;
}
