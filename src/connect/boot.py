import importlib.machinery
import os
from .connect import Connect
import sys

FILE_PATH = os.path.dirname(os.path.realpath(__file__))
BUILD_PATH = "/builder/build/"

CONNECT_NAME = "lib/qcpy_connect" + importlib.machinery.EXTENSION_SUFFIXES[0]
CORE_NAME = "bin/qcpy_core"
QUACK_NAME = "bin/quack_core"
QUACK_GPU_NAME = "bin/quack_core_gpu"

QCPY_CONNECT_FILE_PATH = (
    str(os.path.abspath(os.path.join(FILE_PATH, os.pardir))) + BUILD_PATH + CONNECT_NAME
)

QCPY_CORE_FILE_PATH = (
    str(os.path.abspath(os.path.join(FILE_PATH, os.pardir))) + BUILD_PATH + CORE_NAME
)

QUACK_FILE_PATH = (
    str(os.path.abspath(os.path.join(FILE_PATH, os.pardir))) + BUILD_PATH + QUACK_NAME
)


QUACK_GPU_FILE_PATH = (
    str(os.path.abspath(os.path.join(FILE_PATH, os.pardir)))
    + BUILD_PATH
    + QUACK_GPU_NAME
)

qcpy_connect = Connect(
    [],
    QCPY_CONNECT_FILE_PATH,
    QCPY_CORE_FILE_PATH,
    QUACK_FILE_PATH,
    QUACK_GPU_FILE_PATH,
)
