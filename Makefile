PROJ_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))

# Configuration of extension
EXT_NAME=cliplot
EXT_CONFIG=${PROJ_DIR}extension_config.cmake

# Disable sanitizers and strict warnings that cause issues with incplot-lib dependencies
DISABLE_SANITIZER=1
EXT_DEBUG_FLAGS += -DCXX_EXTRA_DEBUG="-g"

# Include the Makefile from extension-ci-tools
include extension-ci-tools/makefiles/duckdb_extension.Makefile