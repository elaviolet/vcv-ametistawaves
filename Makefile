# Ametista Waves · VCV Rack plugin
# Rack SDK location (the VCV Library build sets RACK_DIR itself)
RACK_DIR ?= ../../Rack-SDK

# shared look of the Ametista Waves plugins:
# in the ametista-waves-vcv workspace the original is one folder up (../shared);
# the copy inside this repository (shared/) is used when building alone (e.g. the VCV Library)
SHARED ?= $(if $(wildcard ../shared/src/AwComponents.hpp),../shared,shared)
FLAGS += -I$(SHARED)/src
# copy the shared graphics and fonts into res/ before building (generated, not in git)
$(shell mkdir -p res/components res/fonts; cp -f $(SHARED)/res/components/*.svg res/components/; cp -f $(SHARED)/res/fonts/*.ttf $(SHARED)/res/fonts/*.txt res/fonts/ 2>/dev/null)

SOURCES += $(wildcard src/*.cpp)
# DaisySP pieces used by Amethysta: pitch shifter, delay line, phasor (MIT, see src/dsp/daisysp/LICENSE)
SOURCES += $(wildcard src/dsp/daisysp/*/*.cpp)
FLAGS += -Isrc/dsp/daisysp -Isrc/dsp/daisysp/Utility

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/plugin.mk

# before a commit: copy the original ../shared into this repository
sync-shared:
	rm -rf shared/src shared/res/components
	mkdir -p shared/src shared/res/components shared/res/fonts
	cp -f ../shared/src/* shared/src/
	cp -f ../shared/res/components/* shared/res/components/
	-cp -f ../shared/res/fonts/* shared/res/fonts/ 2>/dev/null
.PHONY: sync-shared
