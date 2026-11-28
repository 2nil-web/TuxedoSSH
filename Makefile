CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -I src $(shell fltk-config --cxxflags) $(shell pkg-config --cflags libssh2)
LDFLAGS :=
LDLIBS :=

ifeq ($(OS),Windows_NT)
  TARGET_EXT := .exe
  WINDOWS_BUILD := 1
else
  UNAME_S := $(shell uname -s)
  ifeq ($(UNAME_S),MINGW64_NT-10.0)
    TARGET_EXT := .exe
    WINDOWS_BUILD := 1
  endif
  ifneq (,$(findstring MINGW,$(UNAME_S)))
    TARGET_EXT := .exe
    WINDOWS_BUILD := 1
  endif
  ifneq (,$(findstring MSYS,$(UNAME_S)))
    TARGET_EXT := .exe
    WINDOWS_BUILD := 1
  endif
endif

# L'application n'utilise pas OpenGL : inutile de demander --use-gl à FLTK.
ifeq ($(WINDOWS_BUILD),1)
  # Windows : tout est embarqué dans l'exécutable.
  LDFLAGS += -static
  LDLIBS += -lws2_32 $(shell fltk-config --use-images --ldstaticflags | sed 's/.dll//g') $(shell pkg-config --static --libs libssh2) -lcrypto -lpthread
else
  # Linux : FLTK/X11 restent dynamiques (leurs archives .a ne sont pas
  # fournies par Ubuntu), mais libssh2/OpenSSL et leurs dépendances sont
  # liées statiquement.
  LDLIBS += $(shell fltk-config --use-images --ldflags)
  LDLIBS += -Wl,-Bstatic $(shell pkg-config --static --libs libssh2) -lcrypto -Wl,-Bdynamic -lpthread
endif

SRCDIR := src
OBJDIR := build
TARGET := tuxssh$(TARGET_EXT)

# L'icône est embarquée dans l'exécutable sur toutes les plateformes :
# - Windows : ressources PE (ICO + PNG) compilées avec windres ;
# - Linux   : objet ELF contenant le PNG, généré avec "ld -r -b binary".
#             Les symboles générés sont _binary_SmartTuxSSH_png_start/end.
ifeq ($(WINDOWS_BUILD),1)
  CXXFLAGS += -DTUXSSH_EMBEDDED_PNG -I.
  WINDRES ?= windres
  RES_SRC := msvc/TuxedoSSH.rc
  RES_OBJ := $(OBJDIR)/appicon_res.o
  RES_OBJS := $(RES_OBJ)
else
  CXXFLAGS += -DTUXSSH_EMBEDDED_PNG
  PNG_OBJ := $(OBJDIR)/tuxssh_png.o
  RES_OBJS := $(PNG_OBJ)
endif

SOURCES := $(shell find $(SRCDIR) -name '*.cpp' | sort)
OBJECTS := $(patsubst $(SRCDIR)/%.cpp,$(OBJDIR)/%.o,$(SOURCES))
DEPS := $(OBJECTS:.o=.d)

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJECTS) $(RES_OBJS)
	$(LINK.cc) $(OBJECTS) $(RES_OBJS) $(LOADLIBES) $(LDLIBS) -o $@

ifneq ($(RES_OBJ),)
$(RES_OBJ): $(RES_SRC) msvc/resource.h msvc/appicon.ico SmartTuxSSH.png
	@mkdir -p $(dir $@)
	$(WINDRES) -O coff -I. -i $< -o $@
endif

ifneq ($(PNG_OBJ),)
$(PNG_OBJ): SmartTuxSSH.png
	@mkdir -p $(dir $@)
	$(LD) -r -b binary -o $@ $<
endif

$(OBJDIR)/%.o: $(SRCDIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(OBJDIR) $(TARGET)

-include $(DEPS)
