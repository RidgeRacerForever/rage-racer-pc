#ifndef RAGE_HD_PACK_UI_H
#define RAGE_HD_PACK_UI_H
struct OverlayModel;
void HdPackUiSetR4Mount(int (*mount)(void));
void HdPackUiTick(struct OverlayModel *model);
#endif
