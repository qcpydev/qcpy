import functools
import inspect

import numpy as np
from ...connect.boot import qcpy_connect
from ...connect.port_entry import QuantumGates

from ..cd import CircuitDrawing

from ..error import (
    InvalidGateInsertError,
    InvalidQubitPrepError,
    OutOfRangeError,
    QubitsToApplyInvalidTypeError,
)

# qcpy_connect raises qcpy's own errors for bad qubits and gates
qcpy_connect.set_error_types(OutOfRangeError, InvalidGateInsertError)


def qubit_gate(gate: QuantumGates):
    """Single qubit gate: logs the gate on every qubit in qubits_to_apply."""
    gate_id = int(gate)

    def decorate(func):
        theta_param = inspect.signature(func).parameters.get("theta")
        has_theta = theta_param is not None

        # theta is accepted but not sent yet: blocks carry no params so far
        @functools.wraps(func)
        def gate_method(
            self, qubits_to_apply, theta=theta_param.default if has_theta else None
        ) -> None:
            self._add_qubits(gate_id, qubits_to_apply)

        return gate_method

    return decorate


def multi_qubit_gate(gate: QuantumGates, control_count: int = 0):
    """Multi qubit gate: logs one gate on all of its qubits, controls first."""
    gate_id = int(gate)

    def decorate(func):
        parameters = tuple(inspect.signature(func).parameters.values())[1:]
        names = tuple(parameter.name for parameter in parameters)
        defaults = {parameter.name: parameter.default for parameter in parameters}
        qubit_count = sum(
            parameter.default is inspect.Parameter.empty for parameter in parameters
        )

        @functools.wraps(func)
        def gate_method(self, *args, **kwargs) -> None:
            if kwargs or len(args) != len(names):
                func(self, *args, **kwargs)  # raises the usual TypeError on bad args
                args += tuple(
                    kwargs.get(name, defaults[name]) for name in names[len(args) :]
                )

            self._add_multi(gate_id, control_count, args[:qubit_count])

        return gate_method

    return decorate


class QuantumCircuit(qcpy_connect.Log):
    """
    Organizes and handles inputs to multiple qubits, which architecture matrices are
        calculated on, and multiple class functionality that improve user output.

     Args:
         qubits (int): Number of qubits.
         endian (endian): Flag to set the state of the quantum circuit have big
                            endianess.
         prep (chr): to prep all qubits on construction of quantum circuit to be set at
                     a specific gate.
         sparse (bool): Flag to set if the quantum circuit should have it's matrices in sparse.
         gpu (bool): Flag to set if the quantum circuit should run in a GPU process.

     Attributes:
         calculator (GpuSparseCalculator/SparseCalculator/GpuCalculator/BaseCalculator): Sets itself
                     as a class depending on what architecure and improvement algorithms the user
                     provided.
         sparse (bool): From the given flag if the state should use sparse matrices.
         gpu (bool): From the given flag if the calculations should be ran on a GPU arch.
    """

    def __init__(
        self,
        qubits: int,
        endian: str = "",
        prep: str = "z",
        sparse: bool = False,
        gpu: bool = False,
    ):
        self.sparse = sparse
        self.gpu = gpu
        self.qubits = qubits
        self.endian = "big"

        if endian and endian != "big" or endian != "little":
            pass
            # raise endian error

        if prep != "z" and prep != "y" and prep != "x":
            raise InvalidQubitPrepError("Qubit prep is not x,y,or z")

        # creates the circuit in qcpy_core and its page aligned block log,
        # raises OutOfRangeError unless 1 <= qubits <= 64
        super().__init__(qubits)
        qcpy_connect.track(self)

    def __eq__(self, circuit) -> bool:
        """Determines if the states of a given QC and this current one are equal to each other.
        Args:
            gate (str): Character symbol for the target drawing.
            control (int): Control qubit.
            target (int): Target qubit.
        Returns:
            bool: Boolean determinant if this is true or false.
        """
        return False

    __hash__ = object.__hash__  # defining __eq__ removes it; WeakSet needs it

    def __add__(self, circuit) -> None:
        """Combine two quantum circuits together.
        Returns:
            None.
        """
        pass

    def __str__(self) -> str:
        """Prints out a circuit drawing in console.
        Returns:
            str: String output of the quantum circuit drawing.
        """
        # circuit_draw = CircuitDrawing(self.qubits)
        self._print()
        # return circuit_draw.make([])
        return ""

    def __len__(self) -> int:
        """Amount of possible states in the quantum circuit (2^num_qubits).
        Returns:
            int: Number of possible output states.
        """
        return 0

    def set(self, circuit) -> None:
        """Sets the current state to a given one.
        Args:
            circuit (QuantumCircuit): The given state to set to the current one.
        """
        pass

    @property
    def state(self):
        """Get the state of the quantum circuit."""
        self._state()
        return

    @property
    def size(self) -> int:
        """How many qubits are in the quantum circuit.
        Returns:
            int: Number of qubits.
        """
        return 0

    @qubit_gate(QuantumGates.IDENTITY)
    def i(self, qubits_to_apply) -> None:
        """Use the identity gate on the quantum circuit.
        Args:
            qubits_to_apply (int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.HADAMARD)
    def h(self, qubits_to_apply) -> None:
        """Use the hadamard gate on the quantum circuit.
        Args:
            qubits_to_apply (int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.PAULIX)
    def x(self, qubits_to_apply) -> None:
        """Use the Paulix gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.PAULIY)
    def y(self, qubits_to_apply) -> None:
        """Use the Pauliy gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.PAULIZ)
    def z(self, qubits_to_apply) -> None:
        """Use the Pauliz gate on the quantum circuit.
        Args:
            qubit_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.S)
    def s(self, qubits_to_apply) -> None:
        """Use the S gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.SDG)
    def sdg(self, qubits_to_apply) -> None:
        """Use the Sdg gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.T)
    def t(self, qubits_to_apply) -> None:
        """Use the T gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.TDG)
    def tdg(self, qubits_to_apply) -> None:
        """Use the Tdg gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.SX)
    def sx(self, qubits_to_apply) -> None:
        """Use the Sx gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.SXDG)
    def sxdg(self, qubits_to_apply) -> None:
        """Use the Sxdg gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.PHASE)
    def p(self, qubits_to_apply, theta: float = np.pi / 2) -> None:
        """Use the phase gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.RZ)
    def rz(self, qubits_to_apply, theta: float = np.pi / 2) -> None:
        """Use the Rz gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.RY)
    def ry(self, qubits_to_apply, theta: float = np.pi / 2) -> None:
        """Use the Ry gate on the quantum circuit.
        Args:
            qubits to apply(int, arr[int]): qubits to apply the gate to.
        """

    @qubit_gate(QuantumGates.RX)
    def rx(self, qubits_to_apply, theta: float = np.pi / 2) -> None:
        """Use the Rx gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    def u(
        self,
        qubits_to_apply,
        theta: float = np.pi / 2,
        phi: float = np.pi / 2,
        lmbda: float = np.pi / 2,
    ) -> None:
        """Use the U gate on the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """
        # theta, phi and lmbda are not sent yet: blocks carry no params so far
        self._add_qubits(int(QuantumGates.U), qubits_to_apply)

    def custom(self, qubits_to_apply, gate: np.array) -> None:
        """Insert a custom gate into the quantum circuit.
        Args:
            qubits_to_apply(int, arr[int]): qubits to apply the gate to.
        """

    def gatearray(self, gate_array) -> None:
        """Insert an array of gates into the quantum circuit.
        Args:
            circuit (QuantumCircuit): The given state to set to the current one.
        """

    @multi_qubit_gate(QuantumGates.CX, control_count=1)
    def cx(self, control: int, target: int) -> None:
        """Insert a CX (CNot) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CH, control_count=1)
    def ch(self, control: int, target: int) -> None:
        """Insert a CH (Controlled Hadamard) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CY, control_count=1)
    def cy(self, control: int, target: int) -> None:
        """Insert a CY (Controlled Pauliy) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
        """

    @multi_qubit_gate(QuantumGates.CZ, control_count=1)
    def cz(self, control: int, target: int) -> None:
        """Insert a CZ (Controlled Pauliz) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the target.
        """

    @multi_qubit_gate(QuantumGates.CRX, control_count=1)
    def crx(self, control: int, target: int) -> None:
        """Insert a CRX (Controlled RX) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CRY, control_count=1)
    def cry(self, control: int, target: int) -> None:
        """Insert a CRY (Controlled RY) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CRZ, control_count=1)
    def crz(self, control: int, target: int) -> None:
        """Insert a CRZ (Controlled RZ) gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CR1, control_count=1)
    def cr1(self, control: int, target: int) -> None:
        """Insert a CR1 gate into the quantum circuit.
        Args:
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    def multicustom(self, gate: np.array, control: int, target: int) -> None:
        """Insert a custom controlled gate into the quantum circuit.
        Args:
            gate (np.array) gate to insert.
            control (int): qubit to act as the control for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.CCX, control_count=2)
    def ccx(self, control_one: int, control_two: int, target: int) -> None:
        """Insert a CCX (Toffoli) gate into the quantum circuit.
        Args:
            control_one (int): qubit to act as the control one for the gate.
            control_two (int): qubit to act as the control two for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.RCCX, control_count=2)
    def rccx(self, control_one: int, control_two: int, target: int) -> None:
        """Insert a RCCX gate into the quantum circuit.
        Args:
            control_one (int): qubit to act as the control one for the gate.
            control_two (int): qubit to act as the control two for the gate.
            target (int): qubit to act as the target for the gate.
        """

    @multi_qubit_gate(QuantumGates.QFT)
    def qft(self, qubit_one: int, qubit_two: int, qubit_three: int) -> None:
        """Insert the Quantum Fourier Transform algorithm into the circuit.
        Args:
            qubit_one (int): qubit to act as the qubit one for the gate.
            qubit_two (int): qubit to act as the qubit two for the gate.
            qubit_three (int): qubit to act as the qubit three for the gate.
        """

    @multi_qubit_gate(QuantumGates.RC3X)
    def rc3x(self, qubit_1: int, qubit_2: int, qubit_3: int, qubit_4: int) -> None:
        """Insert a RC3X gate into the quantum circuit.
        Args:
            qubit_1 (int): qubit to act as the qubit one for the gate.
            qubit_2 (int): qubit to act as the qubit two for the gate.
            qubit_3 (int): qubit to act as the qubit three for the gate.
            qubit_4 (int): qubit to act as the qubit four for the gate.
        """

    @multi_qubit_gate(QuantumGates.SWAP)
    def swap(self, qubit_one: int, qubit_two: int) -> None:
        """Insert a SWAP gate into the quantum circuit.
        Args:
            qubit_one (int): qubit to act as the qubit one for the gate.
            qubit_two (int): qubit to act as the qubit two for the gate.
        """

    @multi_qubit_gate(QuantumGates.RXX)
    def rxx(self, qubit_one: int, qubit_two: int, theta: float = np.pi / 2) -> None:
        """Insert a RXX gate into the quantum circuit.
        Args:
            qubit one (int): qubit to act as the qubit one for the gate.
            qubit two (int): qubit to act as the qubit two for the gate.
            theta (float): theta value to rotate the gate on the X axis.
        """

    @multi_qubit_gate(QuantumGates.RZZ)
    def rzz(self, qubit_one: int, qubit_two: int, theta: float = np.pi / 2) -> None:
        """Insert a RZZ gate into the quantum circuit.
        Args:
            qubit_one (int): qubit to act as the qubit one for the gate.
            qubit_two (int): qubit to act as the qubit two for the gate.
            theta (float): theta value to rotate the gate on the z axis.
        """
