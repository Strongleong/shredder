#include <assert.h>
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <linux/limits.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include <logcie.h>

#define arg_shift(argc, argv) (assert((argc) > 0), (argc)--, *(argv)++)

static const char *logcie_module = "main";

#define VERSION "v1.0.0"

typedef enum {
  SHRED_MODE_NULL,
  SHRED_MODE_RAND,
  Count_SHRED_MODE,
} SHRED_MODE;

SHRED_MODE shred_mode_from_string(const char *string) {
  assert(Count_SHRED_MODE == 2);

  if (strcmp(string, "null") == 0 || strcmp(string, "NULL") == 0) {
    return SHRED_MODE_NULL;
  } else if (strcmp(string, "rand") == 0 || strcmp(string, "RAND") == 0
          || strcmp(string, "rng") == 0 || strcmp(string, "RNG") == 0) {
    return SHRED_MODE_RAND;
  }

  LOGCIE_ERROR("Can not recognize shred mode '%s'. Using RNG mode by default", string);
  return SHRED_MODE_RAND;
}

static SHRED_MODE shred_mode = SHRED_MODE_RAND;

char get_shred_souce() {
  assert(Count_SHRED_MODE == 2);
  assert(shred_mode < 2);

  switch (shred_mode) {
    case SHRED_MODE_NULL:  return 0; break;
    case SHRED_MODE_RAND:  return rand(); break;
    case Count_SHRED_MODE:
      LOGCIE_FATAL("Reached unreacheble in `get_shred_souce`");
      return 0;
  }
}

typedef enum {
  SHRED_OK = 0,
  SHRED_FILE_EMPTY,
  SHRED_ERROR_CAN_NOT_CHECK, // Could not check file statistics
  SHRED_ERROR_CAN_NOT_OPEN,  // Could not open file to shred
  SHRED_ERROR_CAN_NOT_CLOSE,
  SHRED_ERROR_CAN_NOT_MAP,
  SHRED_ERROR_CAN_NOT_UNMAP,
  Count_SHRED_FILE_ERROR,
} SHRED_FILE_ERROR;

static void logcie_hexdump(uint8_t *memory, uint32_t size) {
  LOGCIE_TRACE("logcie_hexdump");
  char buf[50];
  char *cur = buf;

  for (uint32_t i = 0; i < size; i += 2) {
    if (i % 16 == 0) {
      cur += sprintf(cur, "%07x ", i);
    }

    cur += sprintf(cur, "%02X%02X ", memory[i], memory[i+1]);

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

  uint32_t file = open(filepath, O_RDWR);
  if (file < 0) {
    return SHRED_ERROR_CAN_NOT_OPEN;
  }

  LOGCIE_DEBUG("Mapping %d bytes", st.st_size);
  uint8_t *address = mmap(NULL, st.st_size, PROT_READ|PROT_WRITE, MAP_SHARED, file, 0);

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

  LOGCIE_DEBUG("Unmpping %d bytes", st.st_size);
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
  /* size_t path_len = strlen(path); */
  char filepath[PATH_MAX + 1];

  while ((ent = readdir(dir)) != NULL) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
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
      case Count_SHRED_FILE_ERROR:    break; // skipping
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

void version() {
  fprintf(stderr, "Shredder "VERSION"\n");
}

void usage(const char *progname) {
  fprintf(stderr, "Shredder "VERSION" - fills files with garbage data before deleting them");
  fprintf(stderr, "\n");
  fprintf(stderr, "Usage: %s <FLAGS> file/directory path\n", progname);
  fprintf(stderr, "\n");
  fprintf(stderr, "Flags:\n");
  fprintf(stderr, "   -m --mode [SHRED_MODE]      Shredding algorithm (default: rng)\n");
  fprintf(stderr, "   -l --log-level [LOG_LEVEL]  Min level for logging into stderr (default: info)\n");
  fprintf(stderr, "   -f --log-file [PATH]        File to write logs to (default: stdout)\n");
  fprintf(stderr, "   -s --silent                 Disables logging (default: false)\n");
  fprintf(stderr, "\n");
  fprintf(stderr, "   -h --help                   Show this text\n");
  fprintf(stderr, "   -v --version                Show version\n");
  fprintf(stderr, "\n");
  fprintf(stderr, "Mods available:\n");
  fprintf(stderr, "   - null - Fill with zeroes\n");
  fprintf(stderr, "   - rng  - Fill with random values (default)\n");
  fprintf(stderr, "Logging levels available:\n");
  fprintf(stderr, "   trace, debug, verbose, info, warn, error, fatal\n");
}

// TODO: Arg parsing
int32_t main(int argc, char *argv[]) {
  const char *progname = arg_shift(argc, argv);
  const char *path = NULL;
  Logcie_LogLevel log_level = LOGCIE_LEVEL_INFO;
  const char *log_file_path = NULL; // NULL == stdout
  bool silent = false;

  while (argc > 0) {
    const char *arg = arg_shift(argc, argv);

    if (arg[0] != '-') {
      path = arg;
    } else if (strcmp(arg, "-m") == 0 || strcmp(arg, "--mode") == 0) {
      if (argc == 0) {
        fprintf(stderr, "%s:%d:ERROR: Not enough arguments for flag `%s`\n", __FILE__, __LINE__, arg);
        return 1;
      }
      shred_mode = shred_mode_from_string(arg_shift(argc, argv));
    } else if (strcmp(arg, "-l") == 0 || strcmp(arg, "--log-level") == 0) {
      if (argc == 0) {
        fprintf(stderr, "%s:%d:ERROR: Not enough arguments for flag `%s`\n", __FILE__, __LINE__, arg);
        return 1;
      }
      log_level = logcie_level_from_string(arg_shift(argc, argv));
    } else if (strcmp(arg, "-f") == 0 || strcmp(arg, "--log-file") == 0) {
      if (argc == 0) {
        fprintf(stderr, "%s:%d:ERROR: Not enough arguments for flag `%s`\n", __FILE__, __LINE__, arg);
        return 1;
      }
      log_file_path = (arg_shift(argc, argv));
    } else if (strcmp(arg, "-s") == 0 || strcmp(arg, "--silent") == 0) {
      silent = true;
    } else if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
      usage(progname);
      return 0;
    } else if (strcmp(arg, "-v") == 0 || strcmp(arg, "--version") == 0) {
      version();
      return 0;
    } else {
      fprintf(stderr, "%s:%d:ERROR: Unknown flag '%s'\n", __FILE__, __LINE__, arg);
      return 1;
    }
  }

  if (path == NULL) {
    fprintf(stderr, "ERROR: No path to shred was specified\n");
    usage(progname);
    return 1;
  }

  Logcie_Sink stdout_sink = {0};

  if (!silent) {
    stdout_sink.sink = log_file_path == NULL ? stdout : fopen(log_file_path, "w");
    stdout_sink.min_level = log_level;
    stdout_sink.formatter = logcie_printf_formatter;
    stdout_sink.color = true;
    stdout_sink.fmt = "$L [$M] $m";

    logcie_add_sink(stdout_sink);
  }

  LOGCIE_TRACE("main()");
  LOGCIE_INFO("Shredder."VERSION);

  if (shred_mode == SHRED_MODE_RAND) {
    seed_rng();
  }

  LOGCIE_VERBOSE("Shredding %s", path);
  int exit_code = shred_folder(path);

  if (exit_code == 0) {
    LOGCIE_INFO("All done!");
  }

  if (!silent && stdout_sink.sink != stdout) {
    // Ignoring potential erro beacause program is about to stop anyway
    fclose(stdout_sink.sink);
  }

  return exit_code;
}
