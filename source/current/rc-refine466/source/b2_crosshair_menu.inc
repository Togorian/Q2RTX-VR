// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Togorian, to the extent of rights held in project additions.
#include "b2_crosshair_settings.h"
#include "b2_crosshair_preview.h"

static b2_crosshair_preview_t b2_crosshair_preview;

static bool B2CH_Menu(const menuFrameWork_t *menu)
{
    return menu && menu->name && !strcmp(menu->name,"b2_crosshair");
}

static int B2CH_Field(const menuSlider_t *slider)
{
    if (!slider || !B2CH_Menu(slider->generic.parent) || !slider->cvar) return -1;
    if (!strcmp(slider->cvar->name,"b2_crosshair_radius")) return B2_CH_LENGTH;
    for (unsigned i=0;i<B2_CH_COUNT;i++)
        if (!strcmp(slider->cvar->name,b2_crosshair_fields[i].name)) return (int)i;
    return -1;
}

static bool B2CH_Live(menuSlider_t *slider)
{
    int field=B2CH_Field(slider);
    if (field<0) return false;
    if (field==B2_CH_GAP && b2_crosshair_shape(Cvar_VariableValue("b2_crosshair_shape"))==B2_CH_CIRCLE) {
        slider->curvalue=b2_crosshair_value(B2_CH_GAP,slider->cvar->value);
        return true;
    }
    slider->curvalue=b2_crosshair_value((unsigned)field,slider->curvalue);
    Cvar_SetValue(slider->cvar,slider->curvalue,FROM_MENU);
    return true;
}

static void B2CH_Dependencies(menuFrameWork_t *menu)
{
    if (!B2CH_Menu(menu) || menu->nitems!=B2_CH_COUNT+3) return;
    bool circle=b2_crosshair_shape(Cvar_VariableValue("b2_crosshair_shape"))==B2_CH_CIRCLE;
    ((menuSpinControl_t *)menu->items[0])->curvalue=circle?B2_CH_CIRCLE:B2_CH_CROSS;
    menuSlider_t *length=menu->items[B2_CH_LENGTH+1];
    cvar_t *selected=Cvar_Get(circle?"b2_crosshair_radius":b2_crosshair_fields[B2_CH_LENGTH].name,"100",CVAR_ARCHIVE);
    bool changed=length->cvar!=selected;
    if (changed) {
        length->cvar=selected;
        length->curvalue=b2_crosshair_value(B2_CH_LENGTH,selected->value);
        length->modified=false;
    }
    const char *labels[]={circle?"Line thickness":"Arm thickness",circle?"Circle radius":"Arm length"};
    for (unsigned i=0;i<2;i++) {
        menuCommon_t *row=menu->items[i+1];
        if (strcmp(row->name,labels[i])) {
            Z_Free(row->name);row->name=UI_CopyString(labels[i]);changed=true;
        }
    }
    menuCommon_t *gap=menu->items[B2_CH_GAP+1];
    if (circle) {
        gap->flags|=QMF_GRAYED;
        if (uis.mouseTracker==gap) uis.mouseTracker=NULL;
        if (gap->flags&QMF_HASFOCUS) Menu_SetFocus(menu->items[0]);
    } else gap->flags&=~QMF_GRAYED;
    if (changed) Menu_Init(menu);
}

static menuSound_t B2CH_ShapeChanged(menuCommon_t *item)
{
    menuSpinControl_t *shape=(menuSpinControl_t *)item;
    shape->curvalue=b2_crosshair_shape((float)shape->curvalue);
    Cvar_SetInteger(shape->cvar,shape->curvalue,FROM_MENU);
    B2CH_Dependencies(item->parent);
    return QMS_MOVE;
}

static bool B2CH_Push(menuFrameWork_t *menu)
{
    if (!Menu_Push(menu)) return false;
    menuSpinControl_t *shape=menu->items[0];
    shape->curvalue=b2_crosshair_shape(shape->cvar->value);
    B2CH_Dependencies(menu);
    return true;
}

static menuSound_t B2CH_Reset(menuCommon_t *item)
{
    menuFrameWork_t *menu=item->parent;
    menuSpinControl_t *shape=menu->items[0];
    shape->curvalue=B2_CH_CROSS;B2CH_ShapeChanged(&shape->generic);
    Cvar_SetValue(Cvar_Get("b2_crosshair_radius","100",CVAR_ARCHIVE),100,FROM_MENU);
    for (unsigned i=0;i<B2_CH_COUNT;i++) {
        menuSlider_t *slider=menu->items[i+1];
        slider->modified=true;
        slider->curvalue=b2_crosshair_fields[i].fallback;
        B2CH_Live(slider);
    }
    Menu_SetFocus(item);
    return QMS_IN;
}

#define B2CH_PREVIEW_HEIGHT 112
static void B2CH_Size(menuFrameWork_t *menu)
{
    Menu_Size(menu);
    menu->y1-=B2CH_PREVIEW_HEIGHT/2;
    menu->y2+=B2CH_PREVIEW_HEIGHT/2;
    for (int i=0;i<menu->nitems;i++)
        ((menuCommon_t *)menu->items[i])->y+=B2CH_PREVIEW_HEIGHT/2;
}

static void B2CH_Draw(menuFrameWork_t *menu)
{
    Menu_Draw(menu);
    float values[B2_CH_COUNT];
    for (unsigned i=0;i<B2_CH_COUNT;i++)
        values[i]=((menuSlider_t *)menu->items[i+1])->curvalue;
    float scale=Cvar_VariableValue("b2_world_reticle_scale");
    int shape=b2_crosshair_shape(Cvar_VariableValue("b2_crosshair_shape"));
    b2_crosshair_preview_update(&b2_crosshair_preview,values,shape,
        Cvar_VariableValue("b2_crosshair_radius"),scale,
        Cvar_VariableValue("pt_beam_width"),Cvar_VariableValue("pt_beam_softness"));
    int top=menu->y1+2*MENU_SPACING;
    for (int i=0;i<2;i++) {
        int x=uis.width/2+(i?62:-62);
        R_DrawFill32(x-53,top,106,88,MakeColor(42,42,42,255));
        R_DrawFill32(x,top,53,88,MakeColor(150,150,150,255));
        UI_DrawString(x,top+91,UI_CENTER,i?"Far":"Near");
    }
    color_t colour;
    for (unsigned i=0;i<3;i++) colour.u8[i]=(unsigned char)floorf(
        b2_crosshair_value(B2_CH_RED+i,values[B2_CH_RED+i])+.5f);
    for (unsigned i=0;i<b2_crosshair_preview.count;i++) {
        const b2_crosshair_span_t *span=&b2_crosshair_preview.spans[i];
        colour.u8[3]=span->alpha;
        int left=uis.width/2+(span->panel?62:-62)-53;
        R_DrawFill32(left+span->x,top+span->y,span->width,1,colour.u32);
    }
}

static void UI_B2CHInit(void)
{
    menuFrameWork_t *options=UI_FindMenu("options");
    if (!options || UI_FindMenu("b2_crosshair")) return;
    menuFrameWork_t *menu=UI_Mallocz(sizeof(*menu));
    menu->name=UI_CopyString("b2_crosshair");
    menu->title=UI_CopyString("VR Crosshair Settings");
    menu->push=B2CH_Push; menu->pop=Menu_Pop; menu->free=Menu_Free;
    menu->size=B2CH_Size; menu->draw=B2CH_Draw;
    menu->image=options->image; menu->color=options->color;
    menu->transparent=options->transparent; menu->compact=true;
    B2VR_Spin(menu,"Shape","b2_crosshair_shape","0","Cross","Circle");
    ((menuSpinControl_t *)menu->items[0])->generic.change=B2CH_ShapeChanged;
    Cvar_Get("b2_crosshair_radius","100",CVAR_ARCHIVE);
    for (unsigned i=0;i<B2_CH_COUNT;i++)
        B2VR_Slider(menu,b2_crosshair_fields[i].label,b2_crosshair_fields[i].name,
            b2_crosshair_fields[i].initial,b2_crosshair_fields[i].minimum,
            b2_crosshair_fields[i].maximum,b2_crosshair_fields[i].step,
            i<B2_CH_RED?"%.0f%%":"%.0f");
    B2VR_AddReset320(menu,B2CH_Reset);
    menuAction_t *back=UI_Mallocz(sizeof(*back));
    back->generic.type=MTYPE_ACTION; back->generic.name=UI_CopyString("Back");
    back->generic.activate=B2VR_Action; back->cmd=UI_CopyString("popmenu");
    Menu_AddItem(menu,back);
    List_Append(&ui_menus,&menu->entry);
    menuAction_t *link=UI_Mallocz(sizeof(*link));
    link->generic.type=MTYPE_ACTION;
    link->generic.name=UI_CopyString("VR Crosshair Settings");
    link->generic.uiFlags=UI_CENTER; link->generic.activate=B2VR_Action;
    link->cmd=UI_CopyString("pushmenu b2_crosshair");
    Menu_AddItem(options,link);
    link->generic.condition.cvar=Cvar_Get("b2_openxr","0",0);
    link->generic.condition.value=1; link->generic.condition.equals=true;
}
