/*
 * Files for the XZ-1 (oly_target.h; the E-P2's file.c with the XZ-1 base-directory offset): fopen-like calls on the firmware's
 * whole-file read (fat_load_file) and write (fat_save_file) and the directory delete (fat_dir_op).
 * One file at a time lives in fep2.buf, which is used only through its uncached alias, the address
 * the firmware's DMA reads and writes: the D-cache never holds it. Each firmware call is preceded
 * by a D-cache purge, so no dirty line of the caller's buffers (or of .bss as cleared at start) is
 * written back over what the firmware reads or writes. After a successful write or read the buffer
 * still holds that file, and the next "r" or "a" of the same name uses it without a read. Task
 * context, CPU0; every firmware call runs in the calling task.
 */
#include <oly.h>

#define FEP2_DRIVE_SD 0u
#define FEP2_DIR_ROOT 0u		/* fat_load_file: the card root */
#define FEP2_DIR_BASE 0xFFFFFFFFu	/* fat_save_file: the drive's base directory */
#define FEP2_SAVE_WRITE 0u		/* fat_save_file op: write a whole file */
#define FEP2_DIR_DELETE 2u		/* fat_dir_op op: delete */
#define FEP2_DRIVE_BASE_DIR 0x1Cu	/* fat_drive_info entry: base directory (the E-P2's is 0x18) */
#define FEP2_LOAD_NOFILE 0xE0Cu		/* no such file, empty or larger than the buffer */
#define FEP2_NAME_LEN 11u
#define FEP2_WAIT_MS 10u
#define FEP2_SECTOR 512u

_Static_assert(OLY_FILE_MAX % FEP2_SECTOR == 0, "fat_load_file reads whole sectors");

struct fep2_load_req {		/* fat_load_file */
	uint16_t drive;		/* +0 */
	uint16_t pad;
	uint32_t dir;		/* +4 */
	const char *name;	/* +8: 11 characters */
	uint32_t buf;		/* +0xC: uncached */
	uint32_t max;		/* +0x10 */
	uint32_t r14, r18, r1c;
	uint32_t size;		/* +0x20: set by the callee */
	uint32_t cluster;	/* +0x24: set by the callee */
	uint32_t best;		/* +0x28: set by the callee */
	uint32_t nochain;	/* +0x2C: set by the callee (2 = exFAT file without a FAT chain); the E-P2 has no such field */
};

struct fep2_save_req {		/* fat_save_file, also fat_dir_op's first 0x14 bytes */
	uint32_t r0;
	uint16_t op;		/* +4 */
	uint16_t drive;		/* +6 */
	uint32_t dir;		/* +8 */
	const char *path;	/* +0xC: 0 = none */
	const char *name;	/* +0x10: 11 characters */
	uint32_t buf;		/* +0x14: uncached */
	uint32_t sectors;	/* +0x18: 0 = from len */
	uint32_t len;		/* +0x1C */
	uint32_t r20, ts, r28;	/* +0x24: timestamp, 0 = now */
};

_Static_assert(sizeof(struct fep2_load_req) == 0x30, "fat_load_file request");
_Static_assert(sizeof(struct fep2_save_req) == 0x2C, "fat_save_file request");

/* The firmware's own save and delete requests are 0x80-byte blocks (FUN_6ed7f3f5): the rest stays zero. The
   callee writes past the fields above (fat_save_file up to +0x47, fat_dir_op up to +0x5B), so pass nothing smaller. */
union fep2_dir_req {
	struct fep2_save_req req;
	uint8_t raw[0x80];
};

struct fep2_state {
	bool open;		/* claimed by oly_fopen / oly_fremove */
	char mode;		/* 'r', 'w' or 'a' */
	char name[FEP2_NAME_LEN + 1];
	uint32_t len, pos;
	bool cached;		/* buf holds cache_name as on the card */
	char cache_name[FEP2_NAME_LEN + 1];
	uint32_t cache_len;
	union fep2_dir_req dir_req;
	uint8_t buf[OLY_FILE_MAX] __attribute__((aligned(64)));
};

static struct fep2_state fep2;
static bool fep2_read_only;

void oly_file_read_only(bool on)
{
	fep2_read_only = on;
}

static uint8_t *fep2_buf(void)
{
	return OLY_UNCACHED(fep2.buf);
}

static bool fep2_name_char(char c)
{
	static const char other[] = "!#$%&'()-@^_`{}~";

	if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
		return true;
	for (const char *p = other; *p; p++)
		if (c == *p)
			return true;
	return false;
}

/* "C:\NAME.EXT" -> "NAME    EXT" (upper case, NUL-terminated); false for anything else. */
static bool fep2_name(const char *path, char out[FEP2_NAME_LEN + 1])
{
	unsigned int i = 0, n;

	if (path[0] != 'C' && path[0] != 'c')
		return false;
	if (path[1] != ':' || path[2] != '\\')
		return false;
	path += 3;
	for (n = 0; n < FEP2_NAME_LEN; n++)
		out[n] = ' ';
	out[FEP2_NAME_LEN] = 0;
	for (n = 0; *path && *path != '.'; path++, n++) {
		char c = *path >= 'a' && *path <= 'z' ? *path - 'a' + 'A' : *path;

		if (n == 8 || !fep2_name_char(c))
			return false;
		out[i++] = c;
	}
	if (!n)
		return false;
	if (*path == '.')
		path++;
	for (n = 0, i = 8; *path; path++, n++) {
		char c = *path >= 'a' && *path <= 'z' ? *path - 'a' + 'A' : *path;

		if (n == 3 || !fep2_name_char(c))
			return false;
		out[i++] = c;
	}
	return true;
}

/* fat_load_file keeps a directory entry only if characters 5-8 parse above 0 (FUN_6f1ecea3: stops
   outside '0'..'f', shifts 4 bits per character, adds the value of a hex digit). */
static bool fep2_loadable(const char *name)
{
	uint32_t v = 0;

	for (unsigned int i = 4; i < 8; i++) {
		char c = name[i];

		if (c < '0' || c > 'f')
			break;
		v <<= 4;
		if (c >= '0' && c <= '9')
			v += c - '0';
		else if (c >= 'A' && c <= 'F')
			v += c - 'A' + 10;
		else if (c >= 'a' && c <= 'f')
			v += c - 'a' + 10;
	}
	return v > 0;
}

static bool fep2_same(const char *a, const char *b)
{
	for (unsigned int i = 0; i < FEP2_NAME_LEN; i++)
		if (a[i] != b[i])
			return false;
	return true;
}

static void fep2_copy_name(char *dst, const char *src)
{
	for (unsigned int i = 0; i <= FEP2_NAME_LEN; i++)
		dst[i] = src[i];
}

static void fep2_copy(uint8_t *dst, const uint8_t *src, uint32_t n)
{
	while (n--)
		*dst++ = *src++;
}

/* Claims the file layer: false if another task still has it after OLY_FILE_WAIT_MS. */
static bool fep2_claim(void)
{
	for (uint32_t waited = 0;; waited += FEP2_WAIT_MS) {
		uint32_t psw = oly_irq_save();
		bool taken = !fep2.open;

		if (taken)
			fep2.open = true;
		oly_irq_restore(psw);
		if (taken)
			return true;
		if (waited >= OLY_FILE_WAIT_MS)
			return false;
		fw_OlyTaskSleep(FEP2_WAIT_MS);
	}
}

static void fep2_release(void)
{
	fep2.open = false;
}

/* Reads fep2.name into buf: 0 or the firmware status. */
static uint32_t fep2_load(void)
{
	struct fep2_load_req req = { 0 };
	uint32_t r;

	if (fep2.cached && fep2_same(fep2.cache_name, fep2.name)) {
		fep2.len = fep2.cache_len;
		return 0;
	}
	fep2.cached = false;
	req.drive = FEP2_DRIVE_SD;
	req.dir = FEP2_DIR_ROOT;
	req.name = fep2.name;
	req.buf = (uint32_t)fep2_buf();
	req.max = OLY_FILE_MAX;
	oly_dcache_flush();
	r = fw_fat_load_file(&req) & 0xFFFFu;
	if (r)
		return r;
	fep2.len = req.size;
	fep2.cached = true;
	fep2.cache_len = req.size;
	fep2_copy_name(fep2.cache_name, fep2.name);
	return 0;
}

static struct fep2_save_req *fep2_zero_req(void)
{
	for (unsigned int i = 0; i < sizeof(fep2.dir_req.raw); i++)
		fep2.dir_req.raw[i] = 0;
	return &fep2.dir_req.req;
}

static uint32_t fep2_delete(const char *name)
{
	struct fep2_save_req *req = fep2_zero_req();
	uint8_t *drive = fw_fat_drive_info(FEP2_DRIVE_SD);

	req->op = FEP2_DIR_DELETE;
	req->drive = FEP2_DRIVE_SD;
	req->dir = *(uint32_t *)(drive + FEP2_DRIVE_BASE_DIR);
	req->path = 0;
	req->name = name;
	return fw_fat_dir_op(req) & 0xFFFFu;
}

/* Writes buf[0..len) as fep2.name: 0 or the firmware status. An empty file is a delete: the
   firmware's write allocates no cluster for it. */
static uint32_t fep2_save(void)
{
	struct fep2_save_req *req;
	uint32_t r;

	fep2.cached = false;
	oly_dcache_flush();
	if (!fep2.len)
		return fep2_delete(fep2.name);
	req = fep2_zero_req();
	req->op = FEP2_SAVE_WRITE;
	req->drive = FEP2_DRIVE_SD;
	req->dir = FEP2_DIR_BASE;
	req->path = 0;
	req->name = fep2.name;
	req->buf = (uint32_t)fep2_buf();
	req->sectors = 0;
	req->len = fep2.len;
	r = fw_fat_save_file(req) & 0xFFFFu;
	if (r)
		return r;
	fep2.cached = true;
	fep2.cache_len = fep2.len;
	fep2_copy_name(fep2.cache_name, fep2.name);
	return 0;
}

void *oly_fopen(const char *path, const char *mode)
{
	char name[FEP2_NAME_LEN + 1];
	char m = mode[0];
	uint32_t r = 0;

	if ((m != 'r' && m != 'w' && m != 'a') || (mode[1] && mode[1] != 'b'))
		return NULL;
	if (m != 'r' && fep2_read_only)
		return NULL;
	if (!fep2_name(path, name))
		return NULL;
	if (m != 'w' && !fep2_loadable(name))
		return NULL;
	if (!fep2_claim())
		return NULL;
	fep2_copy_name(fep2.name, name);
	fep2.mode = m;
	fep2.len = 0;
	fep2.pos = 0;
	if (m != 'w') {
		r = fep2_load();
		if (r == FEP2_LOAD_NOFILE && m == 'a')
			r = 0, fep2.len = 0;
	}
	if (r) {
		fep2_release();
		return NULL;
	}
	return &fep2;
}

int oly_fread(void *buf, unsigned int size, unsigned int n, void *fp)
{
	uint32_t bytes;

	if (fp != &fep2 || !fep2.open || fep2.mode != 'r' || !size)
		return 0;
	bytes = fep2.len - fep2.pos;
	if (n < bytes / size)
		bytes = n * size;
	bytes -= bytes % size;
	fep2_copy(buf, fep2_buf() + fep2.pos, bytes);
	fep2.pos += bytes;
	return bytes / size;
}

int oly_fwrite(const void *buf, unsigned int size, unsigned int n, void *fp)
{
	uint32_t bytes;

	if (fp != &fep2 || !fep2.open || fep2.mode == 'r' || !size)
		return 0;
	bytes = OLY_FILE_MAX - fep2.len;
	if (n < bytes / size)
		bytes = n * size;
	bytes -= bytes % size;
	if (bytes)
		fep2.cached = false;
	fep2_copy(fep2_buf() + fep2.len, buf, bytes);
	fep2.len += bytes;
	return bytes / size;
}

int oly_fclose(void *fp)
{
	uint32_t r = 0;

	if (fp != &fep2 || !fep2.open)
		return -1;
	if (fep2.mode != 'r')
		r = fep2_save();
	fep2_release();
	return r;
}

int oly_fremove(const char *path)
{
	char name[FEP2_NAME_LEN + 1];
	uint32_t r;

	if (fep2_read_only || !fep2_name(path, name))
		return -1;
	if (!fep2_claim())
		return -1;
	if (fep2.cached && fep2_same(fep2.cache_name, name))
		fep2.cached = false;
	oly_dcache_flush();
	r = fep2_delete(name);
	fep2_release();
	return r;
}
