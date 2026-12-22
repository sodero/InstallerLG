#---------------------------------------------------------------------------------#
# OS
#---------------------------------------------------------------------------------#
LHA?=lha
CPU?=$(shell uname -m | tr A-Z a-z | tr -d ower)
UNM?=$(shell uname)
ANM:=$(CPU)-$(shell echo $(UNM) | tr A-Z a-z)
ifeq ($(UNM),AmigaOS)
LHAFLAGS?=-r a
SHELL:=sh
else ifeq ($(UNM),MorphOS)
LHAFLAGS?=-r a
else
LHAFLAGS?=mo5
endif
ifeq ($(UNM),Darwin)
SED?=gsed
else
SED?=sed
endif

#-----------------------------------------------------------------------------------#
# Configuration
#-----------------------------------------------------------------------------------#
BLD:=../build
BIN:=Installer
# The binary's name in the archive. Install.info names it as its default tool:
# a tool named 'Installer' may start the system's Installer instead (MorphOS).
ARC:=InstallerLG
CAT:=Catalogs
PRJ:=InstallerLG
TMP:=tmp
STRIP?=
VER?=$(shell grep 'define _VER_' ../src/version.h | cut -d ' ' -f3)
NOW:=$(shell date +%Y-%m-%d || echo 1985-07-23)

# Aminet takes file names of at most 30 characters, the suffix included, and a
# readme named as its archive (wiki.aminet.net/Uploading_instructions). The
# m68k-amigaos readme would be 31: its files are named 68k-amigaos. ANM stays
# the readme's Architecture. RPL, the readme's Replaces: the earlier names on
# Aminet, 1.0.6's m68kamigaos and 1.0.7's m68k-amiga (not 68k-amigaos).
ifeq ($(ANM),m68k-amigaos)
FNM:=68k-amigaos
RPL:=util/sys/InstallerLG.m68k*.lha
else
FNM:=$(ANM)
endif
ifneq ($(filter AmigaOS AROS MorphOS,$(UNM)),)
ifneq ($(shell test `printf %s $(PRJ).$(FNM).readme | wc -c` -le 30 || echo long),)
$(error $(PRJ).$(FNM).readme is longer than Aminet's 30 characters)
endif
endif

#-----------------------------------------------------------------------------------#
# Create LHa archive
#-----------------------------------------------------------------------------------#
$(TMP)/$(PRJ).$(FNM).lha: $(TMP)/$(ARC) $(TMP)/$(CAT) $(TMP)/Install \
						  $(TMP)/Install.info $(TMP)/$(PRJ).guide \
						  $(TMP)/$(PRJ).$(FNM).readme
	cd $(TMP) && $(LHA) $(LHAFLAGS) $(notdir $@) \
	$(filter-out %.lha,$(filter-out %.readme,$(notdir $(wildcard $(TMP)/*))))

#-----------------------------------------------------------------------------------#
# Create temp directory
#-----------------------------------------------------------------------------------#
$(TMP):
	mkdir -p $@

#-----------------------------------------------------------------------------------#
# Build catalogs
#-----------------------------------------------------------------------------------#
$(TMP)/$(CAT): | $(TMP)
	$(RM) -r $@
	$(MAKE) -C $(BLD) cat
	mv $(BLD)/$(CAT) $(TMP)

#-----------------------------------------------------------------------------------#
# Build executable
#-----------------------------------------------------------------------------------#
$(TMP)/$(ARC): | $(TMP)
	$(MAKE) -C $(BLD)
	$(RM) $(TMP)/$(BIN)
	mv $(BLD)/$(BIN) $@
ifneq ($(STRIP),)
	$(STRIP) --strip-debug $@
endif

#-----------------------------------------------------------------------------------#
# Function for template translation
#-----------------------------------------------------------------------------------#
define translate
	cat $(1) \
	| $(SED) -e 's/__CPU__/$(ANM)/' \
	| $(SED) -e 's/__VER__/$(VER)/' \
	| $(SED) -e 's/__NOW__/$(NOW)/' \
	| $(SED) -e 's|__RPL__|$(RPL)|' \
	| $(SED) -e '/^Replaces: *$$/d' \
	> $(2)
endef

#-----------------------------------------------------------------------------------#
# Generate README and AmigaGuide from templates
#-----------------------------------------------------------------------------------#
$(TMP)/$(PRJ).$(FNM).readme: aminet/$(PRJ).readme | $(TMP)
	$(call translate,$^,$@)

$(TMP)/$(PRJ).guide: docs/$(PRJ).guide | $(TMP)
	$(call translate,$^,$@)

#-----------------------------------------------------------------------------------#
# Generate installer script from template
#-----------------------------------------------------------------------------------#
$(TMP)/Install: install/Install | $(TMP)
	$(call translate,$^,$@)

$(TMP)/Install.info: $(UNM)/Install.info | $(TMP)
	cp $(UNM)/Install.info $(TMP)

#-----------------------------------------------------------------------------------#
# Clean
#-----------------------------------------------------------------------------------#
.PHONY: clean
clean:
	$(MAKE) -C $(BLD) $@
	$(RM) -r $(TMP)
