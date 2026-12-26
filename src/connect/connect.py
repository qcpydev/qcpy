from typing import List
import atexit
import importlib.machinery
import importlib.util
import weakref

QUBIT_MAX_SIZE = 64
BLOCK_BYTE_SIZE = 64
QUBIT_BITS_NEEDED = 64


def load_qcpy_connect(path: str):
    """Imports the qcpy_connect extension module from its build path."""
    loader = importlib.machinery.ExtensionFileLoader("qcpy_connect", path)
    spec = importlib.util.spec_from_file_location("qcpy_connect", path, loader=loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


class Connect:
    def __init__(
        self,
        bootargs: List[str],
        qcpy_connect: str,
        qcpy_core: str,
        quack_core: str,
        quack_gpu_core: str,
    ):
        self.qcpy_core_bin_name = qcpy_core
        self.quack_core_bin_name = quack_core
        self.quack_gpu_core_bin_name = quack_gpu_core

        self.qcpy_connect = load_qcpy_connect(qcpy_connect)
        self.bootargs = [
            self.qcpy_core_bin_name,
            self.quack_core_bin_name,
            self.quack_gpu_core_bin_name,
        ] + bootargs
        self.gpu_enabled = True

        """
        try:
            subprocess.check_output(["nvcc", "--version"]).decode()
        except FileNotFoundError:
            self.gpu_enabled = False
        """
        self.bootargs.append("Y" if self.gpu_enabled else "N")

        # boots qcpy_core and quack_core, only the first call per process does
        self.qcpy_connect.boot(self.bootargs)

        # every quantum circuit is a Log: one page aligned block log each
        self.Log = self.qcpy_connect.Log

        # every gate method is a Gate: called straight in C, no python frame
        self.Gate = self.qcpy_connect.Gate

        # circuits with logged gates, flushed at interpreter exit
        self.__live_circuits = weakref.WeakSet()
        atexit.register(self.flush_all)

    def set_error_types(self, out_of_range, invalid_gate_insert) -> None:
        self.qcpy_connect.set_error_types(out_of_range, invalid_gate_insert)

    def __create_qubit_bitmask__(self, to_bitmask: List[int]) -> int:
        bitmask = 0

        for val in to_bitmask:
            if val >= QUBIT_MAX_SIZE:
                return -1

            bitmask |= 1 << val

        return bitmask

    def __create_qubit_bitpack__(self, to_bitpack: List[int]) -> int:
        bitpack = 0
        size = len(to_bitpack)

        if size >= QUBIT_MAX_SIZE:
            return -1

        for i in range(size):
            if to_bitpack[i] >= QUBIT_MAX_SIZE:
                return -1

            bitpack |= to_bitpack[i] << (i * QUBIT_BITS_NEEDED)

        return bitpack

    def __create_quantum_gate_param_bitpack__(self, to_bitpack: List[float]) -> int:
        return 0

    def unpack_qubit_bitpack(self, to_decode: int, size: int) -> List[int]:
        return [
            (to_decode >> (i * QUBIT_BITS_NEEDED)) & (QUBIT_MAX_SIZE - 1)
            for i in range(size)
        ]

    def unpack_qubit_bitmask(self, to_decode: int) -> List[int]:
        res = []
        bitmask = 0
        qubit = 0
        while bitmask < (1 << QUBIT_MAX_SIZE):
            if to_decode & bitmask:
                res.append((qubit - 1))

            bitmask = 0
            bitmask |= 1 << qubit
            qubit += 1

        return res

    def track(self, circuit) -> None:
        self.__live_circuits.add(circuit)

    def flush_all(self) -> None:
        for circuit in list(self.__live_circuits):
            circuit._flush()
