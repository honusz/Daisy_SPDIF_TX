# Project Name
TARGET = Daisy_SPDIF_TX

# Includes FatFS source files within project.
USE_FATFS = 1

# Sources
CPP_SOURCES = Daisy_SPDIF_TX.cpp

# Library Locations
LIBDAISY_DIR = ../DaisyExamples/libDaisy/
DAISYSP_DIR = ../DaisyExamples/DaisySP/

# Core location, and generic Makefile.
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
