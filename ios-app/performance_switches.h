#pragma once

// On/off switches for speed and accuracy, read when the game starts.

#import <UIKit/UIKit.h>

namespace performance_switches {

struct Switch {
  NSString* key;
  NSString* title;
  NSString* help;
  bool byDefault;
};

// The game asks the GPU whether each light is visible before drawing its glow. Off, it uses an
// earlier frame's answer, which can leave a glow dark for one frame. On, it waits for this frame's
// answer, which on the Duo made pictures arrive unevenly (2026-12-18).
inline const Switch kAccurateLightGlows{
    @"Metal.AccurateLightGlows", @"Accurate light glows",
    @"Applies after you fully close and reopen the game. Light glows never blink off, but the game "
    @"waits for the GPU every frame, which can cause stutter.",
    false};

// Starting a sound reopens its decoder; on, the decoder's tables are built once and reused.
inline const Switch kSoundDecoderSpeedUp{
    @"Audio.ReuseDecoderTables", @"Sound decoder speed-up",
    @"Applies after you fully close and reopen the game. Reuses the sound decoder's tables "
    @"instead of rebuilding them for every new sound. Sound is the same; less work for the CPU.",
    true};

inline bool Enabled(const Switch& item) {
  NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
  return [defaults objectForKey:item.key] ? [defaults boolForKey:item.key] : item.byDefault;
}

inline UISwitch* Control(const Switch& item) {
  UISwitch* toggle = [UISwitch new];
  toggle.on = Enabled(item);
  NSString* key = item.key;
  [toggle addAction:[UIAction actionWithHandler:^(UIAction* action) {
    [NSUserDefaults.standardUserDefaults setBool:((UISwitch*)action.sender).isOn forKey:key];
  }] forControlEvents:UIControlEventValueChanged];
  return toggle;
}

inline UILabel* Help(const Switch& item) {
  UILabel* label = [UILabel new];
  label.text = item.help;
  label.font = [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
  label.textColor = UIColor.secondaryLabelColor;
  label.numberOfLines = 0;
  return label;
}

// Every switch, in the order the settings show them.
inline const Switch* const kAll[] = {&kAccurateLightGlows, &kSoundDecoderSpeedUp};

}  // namespace performance_switches
