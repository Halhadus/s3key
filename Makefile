.PHONY: setup test build package emulate
PYTHON ?= workspace/env/python/bin/python
setup:
	python3 tools/setup_workspace.py

test:
	$(PYTHON) tests/run.py --functional --asan

build:
	$(PYTHON) tools/build.py

package:
	$(PYTHON) tools/package.py

emulate:
	$(PYTHON) tools/emulate.py test
