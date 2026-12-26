/* Button names in on-screen texts: they follow the controller in use (PC keyboard, PC pad, GameCube pad,
 * Wii Remote + Nunchuk, Wii Remote alone). Texts are written with placeholders that key_text() fills in:
 *   {A} jump  {B} run  {X} use (get in/out, open, buy)  {Y} back / close  {FIRE} shoot  {WPN} next weapon
 *   {R} grab / next tune  {PU} power-up  {TAUNT} taunt  {START} restart  {HELP} help  {BACK} quit
 *   {MOVE} walk / drive  {CAM} camera  {UPDOWN} up / down in menus
 * A button the controller does not have becomes "-". */
#pragma once

void key_text(char *out, int n, const char *fmt);
const char *key_name(const char *token); /* "" when the controller has no such button */
