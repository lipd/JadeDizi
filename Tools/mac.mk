# Universal products. Helper tools and in-process tests run natively.
MAC := $(BUILD)/mac
MAC_HEADERS := $(wildcard Source/*/*.h) Tools/mac.mk
MAC_FLAGS := -ISource/AU -ISource/UI -ISource/VST3 -ISource/Standalone -ITests -IThirdParty/VST3
UNIVERSAL = $(COMPILE) $(MAC_FLAGS) -DNDEBUG -mmacosx-version-min=12.0 -arch arm64 -arch x86_64
APP_LIBS := -framework CoreAudio -framework CoreMIDI -framework AudioToolbox -framework AudioUnit -framework UniformTypeIdentifiers -framework Cocoa
AU_LIBS := -framework AudioToolbox -framework CoreFoundation -framework AudioUnit -framework Cocoa
VST_EXPORTS := -Wl,-exported_symbol,_GetPluginFactory -Wl,-exported_symbol,_bundleEntry -Wl,-exported_symbol,_bundleExit
AU_PATH = $(CURDIR)/Build/Jade Dizi.component/Contents/MacOS/JadeDizi
VST_PATH = $(CURDIR)/Build/Jade Dizi.vst3/Contents/MacOS/Jade Dizi
STUDIO_TEST = $(CURDIR)/Build/mac/StudioTests.app/Contents/MacOS/JadeDizi
STUDIO := Source/Standalone/App.mm Source/Standalone/Transport.mm Source/Standalone/PhraseView.mm
APP_FILES := $(STUDIO) Source/IO/Sequence.cpp Source/IO/Wav.cpp $(MAC)/Panel.o $(MAC)/Dizi.o

.PHONY: mac app au vst3 test-mac test-ui package-mac
mac: app au vst3

package-mac: mac
	$(PYTHON) -B Tools/package_mac.py

$(MAC):
	mkdir -p "$@"

$(MAC)/Dizi.o: Source/Engine/Dizi.cpp $(MAC_HEADERS) | $(MAC)
	$(UNIVERSAL) -fvisibility=hidden -c $< -o $@

$(MAC)/Panel.o: Source/UI/Panel.mm $(MAC_HEADERS) | $(MAC)
	$(UNIVERSAL) -DJadeDiziPanel=JadeDiziR2AUPanel -fvisibility=hidden -fobjc-arc -c $< -o $@

$(MAC)/icon: Tools/icon.mm | $(MAC)
	$(COMPILE) -fobjc-arc -framework Cocoa $< -o $@

$(MAC)/Jade.icns: $(MAC)/icon
	mkdir -p $(MAC)/Jade.iconset
	$< $(MAC)/Jade.iconset
	iconutil -c icns $(MAC)/Jade.iconset -o $@

$(MAC)/app: Source/Standalone/Main.mm $(APP_FILES) $(MAC_HEADERS)
	$(UNIVERSAL) -DJadeDiziPanel=JadeDiziR2AUPanel -fobjc-arc $(filter %.cpp %.mm %.o,$^) $(APP_LIBS) -o $@

$(MAC)/au: Source/AU/AUPlugin.cpp Source/AU/AUCocoa.mm $(MAC)/Dizi.o $(MAC)/Panel.o $(MAC_HEADERS)
	$(UNIVERSAL) -fvisibility=hidden -DJADE_COCOA=1 -DJadeDiziPanel=JadeDiziR2AUPanel -fobjc-arc -bundle \
		$(filter %.cpp %.mm %.o,$^) $(AU_LIBS) -Wl,-exported_symbol,_JadeDiziFactory -o $@

# A host can load the AU and VST3 at the same time. Use distinct Cocoa class names.
$(MAC)/vst3: Source/VST3/VST3.mm Source/UI/Panel.mm $(MAC)/Dizi.o $(MAC_HEADERS) $(wildcard ThirdParty/VST3/pluginterfaces/*/*.h)
	$(UNIVERSAL) -fvisibility=hidden -DJadeDiziPanel=JadeDiziR2VST3Panel -fobjc-arc -bundle \
		$(filter %.mm %.o,$^) -framework Cocoa $(VST_EXPORTS) -o $@

app: $(MAC)/app $(MAC)/Jade.icns
	Tools/bundle.sh app
au: $(MAC)/au
	Tools/bundle.sh au
vst3: $(MAC)/vst3
	Tools/bundle.sh vst3

HOST = $(COMPILE) $(MAC_FLAGS) -UNDEBUG
$(BUILD)/test-Live: Tests/LiveTests.mm Tests/TonePlayback.h Tests/ToneFixtures.h $(CORE) $(MAC_HEADERS)
	$(HOST) -fobjc-arc $< $(CORE) $(APP_LIBS) -o $@

$(BUILD)/test-AU: Tests/AUTests.cpp Tests/TonePlayback.h Tests/ToneFixtures.h $(CORE) $(MAC_HEADERS)
	$(HOST) $< $(CORE) $(AU_LIBS) -o $@

$(BUILD)/test-AUView: Tests/AUViewTests.mm Tests/LanguageChecks.h $(MAC_HEADERS) | $(BUILD)
	$(HOST) -fobjc-arc $< $(AU_LIBS) -o $@

$(BUILD)/test-VST3: Tests/VstTests.mm Tests/VstHost.h Tests/LanguageChecks.h Tests/TonePlayback.h Tests/ToneFixtures.h $(CORE) $(MAC_HEADERS)
	$(HOST) -fobjc-arc $< $(CORE) -framework Cocoa -o $@

test-mac: mac tones pipes $(BUILD)/test-Live $(BUILD)/test-AU $(BUILD)/test-VST3
	$(BUILD)/test-Live "$(BUILD)/Tones"
	$(BUILD)/test-AU "$(AU_PATH)" "$(BUILD)/Tones"
	$(BUILD)/test-VST3 "$(VST_PATH)" test "$(BUILD)/Tones"

$(MAC)/studio-tests: Tests/StandaloneTests.mm Tests/LanguageChecks.h $(APP_FILES) $(MAC_HEADERS)
	$(HOST) -DJadeDiziPanel=JadeDiziR2AUPanel -fobjc-arc $(filter %.cpp %.mm %.o,$^) $(APP_LIBS) -o $@

.PHONY: studio-tests test-device
studio-tests: $(MAC)/studio-tests $(MAC)/Jade.icns
	Tools/bundle.sh studio-tests

test-device: studio-tests
	"$(STUDIO_TEST)" --verify "$(CURDIR)/Build/Device.png"

test-ui: mac studio-tests $(BUILD)/test-AUView $(BUILD)/test-VST3
	$(BUILD)/test-AUView "$(AU_PATH)"
	$(BUILD)/test-VST3 "$(VST_PATH)" view "$(CURDIR)/Build/VST3.png"
	"$(STUDIO_TEST)" --test "$(CURDIR)/Build/Studio.png"

.PHONY: test-surface
test-surface: $(CORE) | $(BUILD)
	$(PYTHON) -B Tools/windows.py --catalog-only
	$(HOST) -IBuild/windows -fobjc-arc Tests/SurfaceTests.mm $(CORE) -framework Cocoa -o Build/test-surface
	Build/test-surface

.PHONY: test-migration
test-migration: mac $(CORE)
	@test -n "$(OLD_PACK)" || (echo 'Set OLD_PACK to the extracted v1.0.0 folder'; exit 2)
	$(HOST) -fobjc-arc Tests/MigrationTests.mm $(CORE) $(AU_LIBS) -o Build/test-migration
	Build/test-migration save "$(OLD_PACK)"
	Build/test-migration restore "$(CURDIR)/Build"
