# make        compile all examples into bin.linux
# make clean  remove them again

BPUCC = ../bpucc/build/bpucc
QPUCC = ../qpucc/build/qpucc
BIN   = bin.linux

BPU = $(patsubst bpu/%,$(BIN)/%.out,$(wildcard bpu/*.bit))
QPU = $(patsubst qpu/%,$(BIN)/%.out,$(wildcard qpu/*.qc))

all: $(BPU) $(QPU)

$(BIN)/%.bit.out: bpu/%.bit $(BPUCC) | $(BIN)
	$(BPUCC) -o $@ $<

$(BIN)/%.qc.out: qpu/%.qc $(QPUCC) | $(BIN)
	$(QPUCC) -o $@ $<

$(BIN):
	mkdir -p $@

clean:
	rm -f $(BIN)/*.out

.PHONY: all clean
