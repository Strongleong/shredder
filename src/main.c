#include <assert.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

// ---

#include <linux/limits.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define LOGCIE_MODULE "main"
#include <logcie.h>

#define OPTLY_GEN_HELP_FLAG
#define OPTLY_GEN_VERSION_FLAG
#include <optly.h>

#define VERSION "v1.0.0"

typedef enum {
  SHRED_MODE_NULL,
  SHRED_MODE_RAND,
  Count_SHRED_MODE,
} SHRED_MODE;

static SHRED_MODE shred_mode = SHRED_MODE_RAND;

char get_shred_souce() {
  assert(Count_SHRED_MODE == 2);
  assert(shred_mode < 2);

  switch (shred_mode) {
    case SHRED_MODE_NULL: return 0;
    case SHRED_MODE_RAND: return rand();
    default:
      LOGCIE_FATAL("Unknown shred mode: %d", shred_mode);
      return 0;
  }
}

typedef enum {
  SHRED_OK = 0,
  SHRED_FILE_EMPTY,
  SHRED_ERROR_CAN_NOT_CHECK,  // Could not check file statistics
  SHRED_ERROR_CAN_NOT_OPEN,   // Could not open file to shred
  SHRED_ERROR_CAN_NOT_CLOSE,
  SHRED_ERROR_CAN_NOT_MAP,
  SHRED_ERROR_CAN_NOT_UNMAP,
  Count_SHRED_FILE_ERROR,
} SHRED_FILE_ERROR;

static void logcie_hexdump(uint8_t *memory, uint32_t size) {
  LOGCIE_TRACE("logcie_hexdump");
  char  buf[50];
  char *cur = buf;

  for (uint32_t i = 0; i < size; i += 2) {
    if (i % 16 == 0) {
      cur += sprintf(cur, "%07x ", i);
    }

    cur += sprintf(cur, "%02X%02X ", memory[i], memory[i + 1]);

    if (i % 16 == 14) {
      LOGCIE_DEBUG("%s", buf);
      cur = buf;
    }
  }
}

uint32_t shred_folder(const char *path);

SHRED_FILE_ERROR shred_file(char *filepath) {
  LOGCIE_TRACE("shred_file(\"%s\")", filepath);
  struct stat st;

  if (stat(filepath, &st) != 0) {
    return SHRED_ERROR_CAN_NOT_CHECK;
  }

  if (st.st_mode & S_IFDIR) {
    shred_folder(filepath);
    return SHRED_OK;
  }

  if (st.st_size == 0) {
    return SHRED_FILE_EMPTY;
  }

  int file = open(filepath, O_RDWR);
  if (file < 0) {
    return SHRED_ERROR_CAN_NOT_OPEN;
  }

  LOGCIE_DEBUG("Mapping %jd bytes", (intmax_t)st.st_size);
  uint8_t *address = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);

  if (address == NULL) {
    return SHRED_ERROR_CAN_NOT_MAP;
  }

  LOGCIE_DEBUG("File data:");
  logcie_hexdump(address, st.st_size);

  for (uint32_t i = 0; i < st.st_size; i++) {
    address[i] = get_shred_souce();
  }

  LOGCIE_DEBUG("File after:");
  logcie_hexdump(address, st.st_size);

  LOGCIE_DEBUG("Unmapping %jd bytes", (intmax_t)st.st_size);
  if (munmap(address, st.st_size) != 0) {
    return SHRED_ERROR_CAN_NOT_MAP;
  }

  if (close(file) != 0) {
    return SHRED_ERROR_CAN_NOT_CLOSE;
  };

  return SHRED_OK;
}

uint32_t shred_folder(const char *path) {
  LOGCIE_TRACE("shred_folder");

  DIR *dir = opendir(path);

  if (dir == NULL) {
    LOGCIE_FATAL("Could not open directory %s: %s", path, strerror(errno));
    return 1;
  }

  struct dirent *ent;

  char filepath[PATH_MAX + 1];

  while ((ent = readdir(dir)) != NULL) {
    if (
      strcmp(ent->d_name, ".") == 0 ||
      strcmp(ent->d_name, "..") == 0 ||
      ent->d_type == DT_LNK
    ) {
      continue;
    }

    strcpy(filepath, path);
    strcat(filepath, "/");
    strcat(filepath, ent->d_name);

    LOGCIE_INFO("Shredding %s", filepath);
    assert(Count_SHRED_FILE_ERROR == 7);

    switch (shred_file(filepath)) {
      case SHRED_OK:                  LOGCIE_VERBOSE("%s is done", filepath); break;
      case SHRED_FILE_EMPTY:          LOGCIE_INFO("%s is empty, skipping...", filepath); break;
      case SHRED_ERROR_CAN_NOT_CHECK: LOGCIE_ERROR("Could not check file %s: %s", filepath, strerror(errno)); break;
      case SHRED_ERROR_CAN_NOT_OPEN:  LOGCIE_ERROR("Could not open file %s: %s", filepath, strerror(errno)); break;
      case SHRED_ERROR_CAN_NOT_CLOSE: LOGCIE_FATAL("Could not close file %s: %s", filepath, strerror(errno)); break;
      case SHRED_ERROR_CAN_NOT_MAP:   LOGCIE_FATAL("Could not map memory: %s", strerror(errno)); return 1;
      case SHRED_ERROR_CAN_NOT_UNMAP: LOGCIE_FATAL("Could not unmap memory: %s", strerror(errno)); return 1;
      case Count_SHRED_FILE_ERROR:    break;  // skipping
    }
  }

  closedir(dir);
  return 0;
}

void seed_rng(void) {
  LOGCIE_TRACE("seed()");
  struct timespec tp;

  if (clock_gettime(CLOCK_REALTIME, &tp) != 0) {
    LOGCIE_ERROR("Can not seed RNG: %s", strerror(errno));
    LOGCIE_INFO("Switching to NULL mode");
    shred_mode = SHRED_MODE_NULL;
  } else {
    srand(tp.tv_nsec);
  }
}

int main(int argc, char **argv) {
  // Optly stores the selected value first, followed by the choices in Logcie order.
  char *levels[] = {"info", "trace", "debug", "verbose", "info", "warn", "error", "fatal", NULL};

  OptlyCommand command = optly_command(
    "shredder",
    .description = "Overwrite files in a directory with random bytes or zeroes",
    .flags       = optly_flags(
      optly_flag_enum("mode", .shortname = 'm', .description = "Shredding mode", optly_enum_values("rng", "rng", "rand", "null", "RNG", "RAND", "NULL")),
      optly_flag_enum("log-level", .shortname = 'l', .description = "Minimum log level", .value.as_enum = levels),
      optly_flag_string("log-file", .shortname = 'f', .description = "Write logs to a file instead of stdout"),
      optly_flag_bool("silent", .shortname = 's', .description = "Disable logging")
    ),
    .positionals = optly_positionals(
      optly_positional("path", .description = "Directory to shred", .min = 1, .max = 1)
    )
  );

  Logcie_Sink *sink    = logcie_get_default_sink();
  sink->formatter.data = "$L [$M] $m";
  sink->writer.data    = stderr;

  if (argc - 1 > OPTLY_MAX_POSITIONALS) {
    LOGCIE_ERROR("Too many arguments");
    return 1;
  }

  optly_parse_args(argc, argv, &command, VERSION);

  const char *path     = optly_get_positional(&command, "path")->values[0];
  const char *mode     = optly_flag_value_enum(&command, "mode");
  const char *log_path = optly_flag_value_string(&command, "log-file");
  FILE       *log_file = NULL;

  if (strcasecmp(mode, "null") == 0) {
    shred_mode = SHRED_MODE_NULL;
  }

  if (optly_flag_value_bool(&command, "silent")) {
    logcie_remove_all_sinks();
  } else {
    if (log_path != NULL) {
      log_file = fopen(log_path, "w");

      if (log_file == NULL) {
        LOGCIE_ERROR("Could not open log file %s: %s", log_path, strerror(errno));
        return 1;
      }
    }

    for (size_t i = 0; i < Count_LOGCIE_LEVEL; i++) {
      if (strcasecmp(levels[0], levels[i + 1]) == 0) {
        sink->filter = logcie_filter_level_min(i);
        break;
      }
    }

    sink->writer.data = log_file ? log_file : stdout;
  }

  LOGCIE_TRACE("main()");
  LOGCIE_INFO("Shredder." VERSION);

  if (shred_mode == SHRED_MODE_RAND) {
    seed_rng();
  }

  LOGCIE_VERBOSE("Shredding %s", path);
  int exit_code = shred_folder(path);

  if (exit_code == 0) {
    LOGCIE_INFO("All done!");
  }

  if (log_file != NULL) {
    fclose(log_file);
  }

  return exit_code;
}

// TODO: stat() follows symlinks, potentially affecting files outside the target directory
// TODO: logcie_hexdump() logs original file contents at debug level
// TODO: uint32_t loop counter overflows on files ≥4 GiB
// TODO: mmap() failure checked against NULL instead of MAP_FAILED
// TODO: No explicit synchronization to confirm writes reached storage
// TODO: Errors during recursion can still produce successful exit codes
// TODO: Passing an individual file fails because main() always calls shred_folder()
// TODO: strcpy() and strcat() without bounds checking
