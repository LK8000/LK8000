/*
   LK8000 Tactical Flight Computer -  WWW.LK8000.IT
   Released under GNU/GPL License v.2 or later
   See CREDITS.TXT file for authors and copyrights

   $Id: WindowControls.h,v 1.1 2011/12/21 10:35:29 root Exp root $
*/

#if !defined(__WINDOWSCONTROL_H)
#define __WINDOWSCONTROL_H

#include <algorithm>
#include "Screen/LKWindowSurface.h"
#include "Screen/BrushReference.h"
#include "Screen/PenReference.h"
#include "Screen/FontReference.h"
#include "Window/WndCtrlBase.h"
#include "LKObjects.h"
#include <tchar.h>
#include <string.h>
#include <functional>
#include <list>
#include "utils/strcpy.h"
#include "Time/PeriodClock.hpp"

#define IsEmptyString(x)        ((x==NULL) || (x[0]=='\0'))

#define MAXSETCAPTION 254	// max chars in SetCaption, autolimited

#define BORDERTOP    (1<<bkTop)
#define BORDERRIGHT  (1<<bkRight)
#define BORDERBOTTOM (1<<bkBottom)
#define BORDERLEFT   (1<<bkLeft)

constexpr LKColor clBlack(0x00,0x00,0x00);
constexpr LKColor clMaroon(0x00,0x00,0x80);
constexpr LKColor clGreen(0x00,0x80,0x00);
constexpr LKColor clOlive(0x00,0x80,0x80);
constexpr LKColor clNavy(0x80,0x00,0x00);
constexpr LKColor clPurple(0x80,0x00,0x80);
constexpr LKColor clTeal(0x80,0x80,0x00);
constexpr LKColor clGray(0x80,0x80,0x80);
constexpr LKColor clSilver(0xC0,0xC0,0xC0);
constexpr LKColor clRed(0xFF,0x00,0xFF);
constexpr LKColor clLime(0x00,0xFF,0x00);
constexpr LKColor clYellow(0x00,0xFF,0xFF);
constexpr LKColor clBlue(0xFF,0x00,0x00);
constexpr LKColor clFuchsia(0xFF,0x00,0xFF);
constexpr LKColor clAqua(0xFF,0xFF,0x00);
constexpr LKColor clLtGray(0xC0,0xC0,0xC0);
constexpr LKColor clDkGray(0x80,0x80,0x80);
constexpr LKColor clWhite(0xFF,0xFF,0xFF);

#define FORMATSIZE 32
#define UNITSIZE 10

    typedef struct {
      int ItemIndex;
      int DataFieldIndex;
      TCHAR *StringValue;
      TCHAR *StringValueFormatted;
    } ComboListEntry_t;

class ComboList{

  public:

    ComboList(void) {
      ComboPopupDrawListIndex=0;
      ComboPopupItemIndex=-1;
      ComboPopupItemCount=0;
      PropertyDataFieldIndexSaved=-1; 
      std::fill(std::begin(ComboPopupItemList), std::end(ComboPopupItemList), nullptr);
    }

#define ComboPopupLISTMAX 2000   // CAREFUL!
#define ComboPopupITEMMAX 100
#define ComboPopupReopenMOREDataIndex -800001
#define ComboPopupReopenLESSDataIndex -800002
#define ComboPopupNULL -800003

    ComboListEntry_t * CreateItem(  int ItemIndex, int DataFieldIndex,const TCHAR *StringValue,const TCHAR *StringValueFormatted);
    void FreeComboPopupItemList(void);

    int ComboPopupDrawListIndex;
    int ComboPopupItemIndex;
    int ComboPopupItemCount;
    ComboListEntry_t * ComboPopupItemList[ComboPopupLISTMAX]; // RLD make this dynamic later

    int PropertyDataFieldIndexSaved;
    TCHAR PropertyValueSaved[ComboPopupITEMMAX];
    TCHAR PropertyValueSavedFormatted[ComboPopupITEMMAX];


  private:

};

class WndProperty;

class DataField{

  public:

    typedef enum{
     daGet,
     daPut,
     daChange,
     daInc,
     daDec,
     daSpecial,
    }DataAccessKind_t;

    using DataAccessCallback_t = std::function<void(DataField*, DataAccessKind_t)>;

    DataField(WndProperty& Owner, const char *EditFormat, const char *DisplayFormat, DataAccessCallback_t&& OnDataAccess);
    virtual ~DataField(void){};

	virtual void Clear();

  virtual void Special(void);
  virtual void Inc(void);
  virtual void Dec(void);

  virtual void GetData(void);
  virtual void SetData(void);

  virtual bool GetAsBoolean(void) { assert(false); return(false); }
  virtual int GetAsInteger(void) { assert(false); return(0);}
  virtual double GetAsFloat(void) { assert(false); return(0);}
  virtual const TCHAR *GetAsString(void) { assert(false); return(NULL);}
  virtual const TCHAR *GetAsDisplayString(void) { return GetAsString(); }

  virtual bool SetAsBoolean(bool Value){ assert(false); return(false);}
  virtual int SetAsInteger(int Value){ assert(false); return(0);}
  virtual double SetAsFloat(double Value){ assert(false); return(0.0);}
  virtual const TCHAR *SetAsString(const TCHAR *Value){ assert(false); return(NULL);}

  virtual void Set(bool Value) { assert(false); }
  virtual void Set(int Value) { assert(false); }
  virtual void Set(double Value) { assert(false); }
  virtual void Set(const TCHAR *Value) { assert(false); }
  virtual void Set(unsigned Value) { assert(false); }

  virtual int SetMin(int Value) { assert(false); return(0);};
  virtual double SetMin(double Value) { assert(false); return(false);};
  virtual int SetStep(int Value){ assert(false); return(0);};
  virtual double SetStep(double Value){ assert(false); return(false);};
  virtual int SetMax(int Value){ assert(false); return(0);};
  virtual double SetMax(double Value){ assert(false); return(0);};
  void SetUnits(const TCHAR *text) { _tcscpy(mUnits, text); }
  const TCHAR* GetUnits() const { return mUnits; }

  virtual void addEnumText(const TCHAR *Text, const TCHAR *Label = nullptr ) { assert(false); }
  virtual void setEnumLabel(int idx, const TCHAR *Label) { assert(false); }
  virtual void addEnumTextNoLF(const TCHAR *Text) { assert(false); }
  virtual void Sort(int startindex=0) { assert(false); }
	

  void addEnumList(std::initializer_list<const TCHAR*>&& list) {
    for (auto& item : list) {
      addEnumText(item);
    }
  }


	virtual size_t getCount() const { assert(false); return 0; }
	virtual void removeLastEnum() { assert(false); }

  virtual int Find(const TCHAR *Text) { assert(false); return -1; }

  void Use(void){
    mUsageCounter++;
  }

  int Unuse(void){
    mUsageCounter--;
    return(mUsageCounter);
  }

  void SetDisplayFormat(const TCHAR *Value);
  void SetEditFormat(const TCHAR *Value);
  void SetDisableSpeedUp(bool bDisable) {mDisableSpeedup=bDisable;}  // allows combolist to iterate all values
  bool GetDisableSpeedUp(void) {return mDisableSpeedup;}
  void SetDetachGUI(bool bDetachGUI) {mDetachGUI=bDetachGUI;}  // allows combolist to iterate all values w/out triggering external events
  bool GetDetachGUI(void) {return mDetachGUI;}
  virtual int CreateComboList(void) {return 0;};
  virtual bool CreateKeyboard(void) {return false;}

  ComboList* GetCombo(void) { return &mComboList;}
  virtual int SetFromCombo(int iDataFieldIndex, TCHAR *sValue) {return SetAsInteger(iDataFieldIndex);};
  void CopyString(TCHAR * szStringOut, bool bFormatted);

  /**
   * @return true for setting with only two states ("ON"/"OFF").
   * Such setting is displayed by WndProperty as check box instead of combo list.
   */
  virtual bool IsOnOffSetting() const { return false; }

  /**
   * @return true if "ON/OFF" setting is currently "ON" (check box checked).
   */
  virtual bool IsOn() const { return false; }

  /**
   * switch "ON/OFF" setting to it's other state.
   * same effect as selecting the other item of the combo list.
   */
  virtual void ToggleOnOff() {}

  bool SupportCombo = false;  // all Types dataField support combolist except DataFieldString.

  WndProperty& GetOwner() const {
    return mOwnerProperty;
  }

  protected:
    DataAccessCallback_t mOnDataAccess;
    TCHAR mEditFormat[FORMATSIZE+1];
    TCHAR mDisplayFormat[FORMATSIZE+1];
    TCHAR mUnits[UNITSIZE+1];

    WndProperty& mOwnerProperty;

    ComboList mComboList;
    int CreateComboListStepping(void);

  private:

    int mUsageCounter;
    bool mDisableSpeedup;
    bool mDetachGUI;

};

class DataFieldBoolean:public DataField{

  private:
    bool mValue;
    TCHAR mTextTrue[FORMATSIZE+1];
    TCHAR mTextFalse[FORMATSIZE+1];

  public:
    DataFieldBoolean(WndProperty& Owner, const char *EditFormat, const char *DisplayFormat, int Default, const TCHAR *TextTrue, const TCHAR *TextFalse, DataAccessCallback_t&& OnDataAccess):
      DataField(Owner, EditFormat, DisplayFormat, std::move(OnDataAccess)){
		  if (Default) {mValue=true;} else {mValue=false;}
      lk::strcpy(mTextTrue, TextTrue);
      lk::strcpy(mTextFalse, TextFalse);
      SupportCombo=true;

     (mOnDataAccess)(this, daGet);

    };

  void Inc(void) override;
  void Dec(void) override;
  int CreateComboList(void) override;

  bool GetAsBoolean(void) override;
  int GetAsInteger(void) override;
  double GetAsFloat(void) override;
  const TCHAR *GetAsString(void) override;

  bool IsOnOffSetting() const override { return true; }
  bool IsOn() const override { return mValue; }
  void ToggleOnOff() override;

  void Set(int Value) override {
    if (Value>0)
      Set(true);
    else
      Set(false);
  };


  void Set(bool Value) override;

  bool SetAsBoolean(bool Value) override;
  int SetAsInteger(int Value) override;
  double SetAsFloat(double Value) override;
  const TCHAR *SetAsString(const TCHAR *Value) override;

};

typedef struct {
  unsigned int index;
  tstring mText;
  tstring mLabel;
} DataFieldEnumEntry ;

class DataFieldEnum: public DataField {

  private:
    unsigned int mValue;
    std::vector<DataFieldEnumEntry> mEntries;

  public:
    DataFieldEnum(WndProperty& Owner, const char *EditFormat, const char *DisplayFormat,
      int Default,
      DataAccessCallback_t&& OnDataAccess):
      DataField(Owner, EditFormat, DisplayFormat, std::move(OnDataAccess)) {
      SupportCombo=true;

      if (Default>=0)
	{ mValue = Default; }
      else
	{mValue = 0;}
      if (mOnDataAccess) {
	(mOnDataAccess)(this, daGet);
      }
    };
      ~DataFieldEnum();

  void Clear() override;
  void Inc(void) override;
  void Dec(void) override;
  int CreateComboList(void) override;


  void addEnumTextNoLF(const TCHAR *Text) override;
  void addEnumText(const TCHAR *Text, const TCHAR *Label) override;
  void setEnumLabel(int idx, const TCHAR *Label) override;

	size_t getCount() const override { return mEntries.size(); }
	void removeLastEnum() override;

  int Find(const TCHAR *Text) override ;

  int GetAsInteger(void) override;
  const TCHAR *GetAsString(void) override;
  const TCHAR *GetAsDisplayString(void) override;
  bool GetAsBoolean() override;

  bool IsOnOffSetting() const override;
  bool IsOn() const override;
  void ToggleOnOff() override;

  void Set(unsigned Value) override;
  void Set(int Value) override { Set((unsigned)Value); }
  void Set(bool Value) override { Set(Value?1:0); }

  void Set(const TCHAR *Value) override {
    Set(Find(Value));
  }

  int SetAsInteger(int Value) override;
  void Sort(int startindex=0) override;
};

#define DFE_MAX_FILES 300

class DataFieldFileReader: public DataField {
public:

  struct Entry {
    TCHAR *mLabel;
    TCHAR *mFilePath;
  };
 
 private:

  bool OnScanFile(const TCHAR* name, const TCHAR* relative_path);

  typedef std::vector<Entry> file_list_t;

  file_list_t::size_type mValue = 0;
  file_list_t file_list = {{nullptr, nullptr}}; // initialize with first blank entry

 public:
  DataFieldFileReader(WndProperty& Owner, const char *EditFormat, const char *DisplayFormat, DataAccessCallback_t&& OnDataAccess);
  ~DataFieldFileReader();

	void Clear() override;

  void Inc(void) override;
  void Dec(void) override;
  int CreateComboList(void) override;

  /**
   * 
   * @param fname : text to display in combo list
   * @param fpname : file Path relative ScanDirectoryTop @subdir
   */
  void addFile(const TCHAR *fname, const TCHAR *fpname);
  
  
  int GetNumFiles(void);

  int GetAsInteger(void) override;
  const TCHAR *GetAsString(void) override;

  int GetLabelIndex(const TCHAR* label);

  /**
   * find and select existing item.
   * 
   * @param text : file Path relative ScanDirectoryTop @subdir
   * @return : true if item exists
   */
  bool Lookup(const TCHAR* text);
  
  /**
   * @return file Path relative ScanDirectoryTop @subdir
   */
  const TCHAR* GetPathFile(void) const;

  void Set(int Value) override;

  int SetAsInteger(int Value) override;

  void Sort(int startindex=0) override;

  gcc_nonnull_all
  void ScanDirectoryTop(const TCHAR *subdir, const TCHAR **suffix_filters, size_t filter_count, size_t sort_start_index);

  template <size_t filter_count> gcc_nonnull_all
  void ScanDirectoryTop(const TCHAR *subdir, const TCHAR *(&suffix_filters)[filter_count], size_t sort_start_index = 0) {
    ScanDirectoryTop(subdir, suffix_filters, filter_count, sort_start_index);
  }

  gcc_nonnull_all
  void ScanDirectoryTop(const TCHAR *subdir, const TCHAR *suffix_filter, size_t sort_start_index = 0) {
    const TCHAR* suffix_filters[] = { suffix_filter };
    ScanDirectoryTop(subdir, suffix_filters, sort_start_index);
  }

  gcc_nonnull_all
  void ScanSystemDirectoryTop(const TCHAR *subdir, const TCHAR **suffix_filters, size_t filter_count, size_t sort_start_index);

  template <size_t filter_count> gcc_nonnull_all
  void ScanSystemDirectoryTop(const TCHAR *subdir, const TCHAR *(&suffix_filters)[filter_count], size_t sort_start_index = 0) {
    ScanSystemDirectoryTop(subdir, suffix_filters, filter_count, sort_start_index);
  }

  gcc_nonnull_all
  void ScanSystemDirectoryTop(const TCHAR *subdir, const TCHAR *suffix_filter, size_t sort_start_index = 0) {
    const TCHAR* suffix_filters[] = { suffix_filter };
    ScanSystemDirectoryTop(subdir, suffix_filters, sort_start_index);
  }


protected:

};



#define OUTBUFFERSIZE 128

class DataFieldInteger:public DataField{

  private:
    int mValue;
    int mMin;
    int mMax;
    int mStep;
    PeriodClock mTmLastStep;
    int mSpeedup;
    TCHAR mOutBuf[OUTBUFFERSIZE+1];

  protected:
    int SpeedUp(bool keyup);
  public:
    DataFieldInteger(WndProperty& Owner, const char* EditFormat, const char* DisplayFormat, int Min, int Max, int Default, int Step, DataAccessCallback_t&& OnDataAccess):
      DataField(Owner, EditFormat, DisplayFormat, std::move(OnDataAccess)) {
      mMin = Min;
      mMax = Max;
      mValue = Default;
      mStep = Step;

      SupportCombo=true;
     (mOnDataAccess)(this, daGet);

    };

  void Inc(void) override;
  void Dec(void) override;
  int CreateComboList(void) override;
  bool CreateKeyboard(void) override;

  bool GetAsBoolean(void) override;
  int GetAsInteger(void) override;
  double GetAsFloat(void) override;
  const TCHAR *GetAsString(void) override;
  const TCHAR *GetAsDisplayString(void) override;

  void Set(int Value) override;
  int SetMin(int Value) override {mMin=Value; return(mMin);}
  int SetMax(int Value) override {mMax=Value; return(mMax);}

  bool SetAsBoolean(bool Value) override;
  int SetAsInteger(int Value) override;
  double SetAsFloat(double Value) override;
  const TCHAR *SetAsString(const TCHAR *Value) override;

};

class DataFieldFloat:public DataField{

  private:
    double mMin;
    double mMax;
    double mStep;
    PeriodClock mTmLastStep;
    int mSpeedup;
    int mFine;
    bool mExactInput = false;


  protected:
    double mValue;
    TCHAR mOutBuf[OUTBUFFERSIZE+1];
    int mInputSize = 20; // for the keyboard, with the terminating null


    double SpeedUp(bool keyup);


  public:
    DataFieldFloat(WndProperty& Owner, const char* EditFormat, const char* DisplayFormat, double Min, double Max, double Default, double Step, int Fine, DataAccessCallback_t&& OnDataAccess):
      DataField(Owner, EditFormat, DisplayFormat, std::move(OnDataAccess)){
      mMin = Min;
      mMax = Max;
      mValue = Default;
      mStep = Step;
      mFine = Fine;

      SupportCombo=true;
     (mOnDataAccess)(this, daGet);

    };

  void Inc(void) override;
  void Dec(void) override;
  int CreateComboList(void) override;
  bool CreateKeyboard(void) override;
  int SetFromCombo(int iDataFieldIndex, TCHAR *sValue) override;

  bool GetAsBoolean(void) override;
  int GetAsInteger(void) override;
  double GetAsFloat(void) override;
  const TCHAR *GetAsString(void) override;
  const TCHAR *GetAsDisplayString(void) override;

  void Set(int Value) override { Set((double)Value); };


  void Set(double Value) override;
  double SetMin(double Value) override;
  double SetMax(double Value) override;
  double SetStep(double Value) override;

  /**
   * true : value typed with the keyboard is kept as typed, not rounded to Step.
   */
  void SetExactInput(bool Value) { mExactInput = Value; }

  bool SetAsBoolean(bool Value) override;
  int SetAsInteger(int Value) override;
  double SetAsFloat(double Value) override;
  const TCHAR *SetAsString(const TCHAR *Value) override;

  /** no more than this number of characters can be typed with the keyboard */
  void SetInputLength(int Value) {
    mInputSize = Value + 1;
  }
};

class DataFieldTime : public DataFieldFloat {
public:
  DataFieldTime(WndProperty& Owner, const char* EditFormat, const char* DisplayFormat, double Min, double Max, double Default, double Step, int Fine, DataAccessCallback_t&& OnDataAccess):
          DataFieldFloat(Owner, EditFormat, DisplayFormat, Min, Max, Default, Step, Fine, std::move(OnDataAccess)) {}

  const TCHAR *GetAsDisplayString(void) override;
};

#define EDITSTRINGSIZE 64

class DataFieldString:public DataField{

  private:
    TCHAR mValue[EDITSTRINGSIZE];

  public:
    DataFieldString(WndProperty& Owner, const char *EditFormat, const char *DisplayFormat, const TCHAR *Default, DataAccessCallback_t&& OnDataAccess):
      DataField(Owner, EditFormat, DisplayFormat, std::move(OnDataAccess)){
      lk::strcpy(mValue, Default);
      SupportCombo=false;
    };

  const TCHAR *SetAsString(const TCHAR *Value) override;
  void Set(const TCHAR *Value) override;

  const TCHAR *GetAsString(void) override;

  bool CreateKeyboard() override;

};

typedef enum{
  bkNone,
  bkTop,
  bkRight,
  bkBottom,
  bkLeft
}BorderKind_t;

class WndForm;

class WindowControl : public WndCtrlBase {
    friend class WndForm;
    friend class WndProperty;

  private:

    WindowControl *mOwner;
    WndForm *mParentWndForm;

    int  mBorderKind;

    LKColor mColorBack;
    LKColor mColorFore;
    LKBrush mBrushBk;
    LKBrush mBrushBorder;

    int mTag;
    bool mReadOnly;

    static int InstCount;

  protected:

    bool mCanFocus;
    bool mDontPaintSelector;

    std::list<WindowControl*> mClients;

    virtual void PaintBorder(LKSurface& Surface);
    virtual void PaintSelector(LKSurface& Surface);

    bool OnPaint(LKSurface& Surface, const RECT& Rect) override;

  public:
    const TCHAR* GetCaption(void) const { return GetWndText(); }

    virtual void CalcChildRect(int& x, int& y, int& cx, int& cy) const;

	// only Call by final contructor or overwrite
    virtual void AddClient(WindowControl *Client);

    virtual void Paint(LKSurface& Surface);

    WindowControl *GetCanFocus(void);
    bool SetCanFocus(bool Value);

    bool GetReadOnly(void){return(mReadOnly);};
    virtual bool SetReadOnly(bool Value);

    int  GetBorderKind(void);
    virtual int  SetBorderKind(int Value);

    virtual LKColor SetForeColor(const LKColor& Value);
    const LKColor& GetForeColor(void) const {return(mColorFore);};

    virtual LKColor SetBackColor(const LKColor& Value);
    const LKColor& GetBackColor(void) const {return(mColorBack);};

    BrushReference GetBackBrush() const {
        if( mBrushBk) {
            return mBrushBk;
        } else if (GetParent()) {
            return GetParent()-> GetBackBrush();
        } else {
            return LKBrush_FormBackGround;
        }
    }

    void SetBorderColor(const LKColor& Color) { mBrushBorder.Create(Color);}

    virtual void SetCaption(const TCHAR *Value);

    virtual WindowControl* GetClientArea(void) { return (this); }

    virtual WindowControl *GetParent(void) const {return(mOwner);};
    virtual WndForm *GetParentWndForm(void) {return(mParentWndForm);}

    int GetTag(void){return(mTag);};
    int SetTag(int Value){mTag = Value; return(mTag);};

    void SetTop(int Value);
    void SetLeft(int Value);
    void SetWidth(unsigned int Value);
    void SetHeight(unsigned int Value);

    WindowControl *FocusNext(WindowControl *Sender);
    WindowControl *FocusPrev(WindowControl *Sender);

    WindowControl(WindowControl *Owner, const TCHAR *Name, int X, int Y, int Width, int Height, bool Visible=true);
    ~WindowControl(void);

    void Destroy() override;

    void PaintSelector(bool Value){mDontPaintSelector = Value;};

    template<typename TypeT = WindowControl>
    TypeT* FindByName(const TCHAR *Name) {
      static_assert(std::is_base_of_v<WindowControl, TypeT>, "template parameters must have `WindowControl` as base class");
      WindowControl* pWnd = FindChild(Name);
      auto pTypeT = dynamic_cast<TypeT*>(pWnd);
      assert(pWnd == pTypeT); // ctrl found is not an instance of the requested class
      return pTypeT;
    }

    void ForEachChild(std::function<void(WindowControl*)> visitor);

protected:

    WindowControl *FindChild(const TCHAR *Name);

    void OnSetFocus() override;
    void OnKillFocus() override;

    bool OnClose() override{
        SetVisible(false);
        return true;
    }

};

class WndFrame:public WindowControl{

  public:

    WndFrame(WindowControl *Owner, const TCHAR *Name,
             int X, int Y, int Width, int Height):
      WindowControl(Owner, Name, X, Y, Width, Height)
    {

      mLastDrawTextHeight = 0;
      mIsListItem = false;
      mLButtonDown = false;
      SetForeColor(GetParent()->GetForeColor());
      SetBackColor(GetParent()->GetBackColor());
      mCaptionStyle = DT_EXPANDTABS
      | DT_LEFT
      | DT_NOCLIP
      | DT_WORDBREAK;
    };

    UINT GetCaptionStyle(void){return(mCaptionStyle);};
    UINT SetCaptionStyle(UINT Value);

    int GetLastDrawTextHeight(void){return(mLastDrawTextHeight);};

    void SetIsListItem(bool Value){mIsListItem = Value;};


    bool OnLButtonDown(const POINT& Pos) override;

    void Paint(LKSurface& Surface) override;

  protected:

    bool OnKeyDown(unsigned KeyCode) override;

    bool mIsListItem;

    int mLastDrawTextHeight;
    UINT mCaptionStyle;
    bool mLButtonDown;


};

class WndListFrame:public WndFrame{

  public:

    typedef struct{
      int TopIndex;
      int BottomIndex;
      int ItemIndex;
      int DrawIndex;
//      int SelectedIndex;
      int ScrollIndex;
      int ItemCount;
      int ItemInPageCount;
    }ListInfo_t;

    using OnListCallback_t = std::function<void(WndListFrame*, ListInfo_t*)>;

    WndListFrame(WindowControl *Owner, TCHAR *Name, int X, int Y,
                 int Width, int Height, OnListCallback_t&& OnListCallback);

    bool OnMouseMove(const POINT& Pos) override;
    bool OnItemKeyDown(WindowControl *Sender, unsigned KeyCode);
    int PrepareItemDraw(void);
    void ResetList(void);

    void SetEnterCallback(OnListCallback_t&& OnListCallback) {
        mOnListEnterCallback = std::move(OnListCallback);
    }


    void RedrawScrolled(bool all);
    bool RecalculateIndices(bool bigscroll);
    void Redraw() override;

    int GetItemIndex() { 
      return (mListInfo.ScrollIndex + mListInfo.ItemIndex);
    }

    int GetDrawIndex() { 
      return (mListInfo.ScrollIndex + mListInfo.DrawIndex);
    }

    void SetItemIndexPos(int iValue);

    void SetItemIndex(int iValue);
    void SelectItemFromScreen(int xPos, int yPos, RECT *rect, bool select);

    void CalcChildRect(int& x, int& y, int& cx, int& cy) const override;

protected:
    int GetScrollBarWidth();
    int GetScrollBarHeight (void);

    int GetScrollBarTop() { return GetScrollBarWidth(); }

    int GetScrollIndexFromScrollBarTop(int iScrollBarTop);
    int GetScrollBarTopFromScrollIndex();


    void DrawScrollBar(LKSurface& Surface);

    void Paint(LKSurface& Surface) override;

#ifdef WIN32
    bool OnLButtonDownNotify(Window* pWnd, const POINT& Pos) override;
#endif

    bool OnLButtonDown(const POINT& Pos) override;
    bool OnLButtonUp(const POINT& Pos) override;

private:
    constexpr static int ScrollbarWidthInitial = 32;
    int ScrollbarWidth;


    OnListCallback_t mOnListCallback;
    OnListCallback_t mOnListEnterCallback;
    ListInfo_t mListInfo;

    RECT rcScrollBarButton;
    RECT rcScrollBar;
    POINT mScrollStart;
    int mMouseScrollBarYOffset; // where in the scrollbar button was mouse down at
    bool mMouseDown;
    bool mCaptureScrollButton; // scrolling using scrollbar in progress
    bool mCaptureScroll; // "Smartphone like" scrolling in progress

};

class WndOwnerDrawFrame:public WndFrame{

  public:
    using OnPaintCallback_t = std::function<void(WndOwnerDrawFrame*, LKSurface&)>;

    WndOwnerDrawFrame(WindowControl *Owner, TCHAR *Name, int X, int Y, int Width, int Height, OnPaintCallback_t&& OnPaintCallback):
      WndFrame(Owner, Name, X, Y, Width, Height), mOnPaintCallback(std::move(OnPaintCallback))
    {
      SetForeColor(GetParent()->GetForeColor());
      SetBackColor(GetParent()->GetBackColor());

    };

    void SetOnPaintNotify(OnPaintCallback_t&& OnPaintCallback){
      mOnPaintCallback = std::move(OnPaintCallback);
    }

  protected:

    OnPaintCallback_t mOnPaintCallback;
    virtual void Paint(LKSurface& Surface);

};

extern WindowControl *ActiveControl;
extern WindowControl *LastFocusControl;

#define mrOK             2
#define mrCancel         3

class WndForm:public WindowControl{

    using OnTimerNotify_t = std::function<bool(WndForm*)>;
    using OnKeyDownNotify_t = std::function<bool(WndForm*, unsigned)>;
    using OnKeyUpNotify_t = std::function<bool(WndForm*, unsigned)>;
    using OnUser_t = std::function<bool(WndForm*, unsigned)>;

  protected:

    int mModalResult;
    LKColor mColorTitle;
    BrushReference mhBrushTitle;
    FontReference mhTitleFont;
    WindowControl *mClientWindow;
    RECT mClientRect;
    RECT mTitleRect;

    bool mModal;

    OnTimerNotify_t mOnTimerNotify;
    OnKeyDownNotify_t mOnKeyDownNotify;
    OnKeyUpNotify_t mOnKeyUpNotify;
    OnUser_t mOnUser;

    void Paint(LKSurface& Surface) override;

  public:

    WndForm(const TCHAR *Name, const TCHAR *Caption, int X, int Y, int Width, int Height, bool Modal = true);
    ~WndForm(void);
    void Destroy(void) override;

    WindowControl* GetClientArea() override { return (mClientWindow ?mClientWindow:WindowControl::GetClientArea()); }
    WndForm* GetParentWndForm(void) override { return (this);}

    void AddClient(WindowControl *Client) override;

    bool OnClose(void) override {
      mModalResult = mrCancel;
      WindowControl::OnClose();
      return true;
    }

    PeriodClock enterTime;

    int GetModalResult(void){return(mModalResult);};
    int SetModalResult(int Value){mModalResult = Value;return(Value);};

    FontReference SetTitleFont(FontReference Value);

    int ShowModal(void);
    void Show() override;

    void SetCaption(const TCHAR *Value) override;

    int  SetBorderKind(int Value) override;

    LKColor SetForeColor(const LKColor& Value) override;
    LKColor SetBackColor(const LKColor& Value) override;
    void SetFont(FontReference Value) override;

    void SetKeyDownNotify(OnKeyDownNotify_t KeyDownNotify) {
        mOnKeyDownNotify = KeyDownNotify;
    }

    void SetKeyUpNotify(OnKeyUpNotify_t KeyUpNotify) {
        mOnKeyUpNotify = KeyUpNotify;
    }

    void SetTimerNotify(unsigned uTime, OnTimerNotify_t OnTimerNotify) {
        mOnTimerNotify = OnTimerNotify;
        if(OnTimerNotify && uTime > 0) {
            StartTimer(uTime);
        } else {
            StopTimer();
        }
    }

    void SetOnUser(OnUser_t OnUser) {
        mOnUser = OnUser;
    }

  void ReinitialiseLayout(const RECT& Rect) { }

protected:
    bool OnKeyDownNotify(Window* pWnd, unsigned KeyCode) override;

    bool OnKeyUpNotify(Window* pWnd, unsigned KeyCode) override {
        return (mOnKeyUpNotify && (mOnKeyUpNotify)(this, KeyCode));
    }

    void OnTimer() override {
        if(mOnTimerNotify) {
            mOnTimerNotify(this);
        }
    }

    bool OnUser(unsigned id) override {
      return (mOnUser && mOnUser(this, id));
    }

    void OnDestroy() override {
      mModalResult = mrCancel;
      WndCtrlBase::OnDestroy();
    }

    /// After outer resize, re-sync client area (title + borders); see SetCaption.
    bool OnSize(int cx, int cy) override;
};

#define LEDMODE_DISABLED    0
#define LEDMODE_REDGREEN    1
#define LEDMODE_OFFGREEN    2
#define LEDMODE_MANUAL      3

#define LEDCOLOR_BLACK    0U
#define LEDCOLOR_RED      1U
#define LEDCOLOR_GREEN    2U
#define LEDCOLOR_BLUE     3U
#define LEDCOLOR_YELLOW   4U
#define LEDCOLOR_ORANGE   5U
#define LEDCOLOR_LGREEN   6U
#define LEDCOLOR_DGREEN   7U
#define LEDCOLOR_CYAN     8U
#define MAXLEDCOLORS      9U



class WndButton:public WindowControl{
  public:
    using ClickNotifyCallback_t = std::function<void(WndButton*)>;

  protected:
    void DrawPushButton(LKSurface& Surface);

  private:

    void Paint(LKSurface& Surface) override;
    bool mDown;
    bool mSelected;  // persistent "pushed" look for selected state (e.g. approach Direct/Circuit)
    bool mDefault;
    unsigned short mLedMode;   // 0=no led  1=OnOff mode  2=manual (choose colors)
    bool mLedOnOff;            // if mLedUse=1  this is used to toggle false=orange/true=green
    unsigned short mLedSize;   // override default size
    unsigned short mLedColor;  // in manual mode, use LEDCOLOR_xxx, default is Black. 

    int mLastDrawTextHeight;
    ClickNotifyCallback_t mOnClickNotify;

  public:

    WndButton(WindowControl *Parent, const TCHAR *Name, const TCHAR *Caption, int X, int Y, int Width, int Height, ClickNotifyCallback_t&& Function);

    bool OnLButtonDown(const POINT& Pos) override;
    bool OnLButtonUp(const POINT& Pos) override;
    bool OnLButtonDblClick(const POINT& Pos) override;

    bool OnKeyDown(unsigned KeyCode) override;
    bool OnKeyUp(unsigned KeyCode) override;

    virtual void LedSetMode(unsigned short leduse);
    virtual void LedSetSize(unsigned short ledsize);
    virtual void LedSetColor(unsigned short ledcolor);
    virtual void LedSetOnOff(bool ledonoff);

    void SetOnClickNotify(ClickNotifyCallback_t&& Function){
      mOnClickNotify = std::move(Function);
    }

    void SetSelected(bool selected);
    bool GetSelected() const { return mSelected; }
};



#define STRINGVALUESIZE         128

class WndProperty:public WindowControl{
  public:  
    using OnHelpCallback_t = std::function<void(WndProperty*)>;

  private:

    RECT mEditRect;

    FontReference mhValueFont;
    int  mBitmapSize;
    int  mCaptionWidth;
    RECT mHitRectUp;
    RECT mHitRectDown;
    bool mDownDown;
    bool mUpDown;
    bool mUseKeyboard;
    bool mMultiLine;

    void Paint(LKSurface& Surface) override;

    int CallSpecial(void);
    int IncValue(void);
    int DecValue(void);

    DataField *mDataField;
    tstring mValue;

    void UpdateButtonData();
    bool mDialogStyle;

    bool IsCheckBox() const {
      return (mDataField && mDataField->IsOnOffSetting());
    }
    bool GetCheckBoxRect(RECT& rc) const;
    bool GetHelpIconRect(RECT& rc) const;
    bool IsCaptionPos(const POINT& Pos) const;
    void PaintCheckBox(LKSurface& Surface);
    void PaintHelpIcon(LKSurface& Surface);
    void SetCheckBoxState(bool bOn);
    void ToggleCheckBox();

    OnHelpCallback_t mOnHelpCallback;
    TCHAR *mHelpText = nullptr;

  public:

    WndProperty(WindowControl *Parent, TCHAR *Name, TCHAR *Caption, int X, int Y, int Width, int Height, int CaptionWidth, int MultiLine, OnHelpCallback_t&& Function);
    ~WndProperty(void);
    void Destroy(void) override;

    void SetHelpText(const TCHAR *Value);
    bool HasHelpText() const { 
      return (mHelpText||mOnHelpCallback); 
    }

    int OnHelp();

    bool SetReadOnly(bool Value) override;
    bool SetUseKeyboard(bool Value);

    void RefreshDisplay(void);

    void SetFont(FontReference Value) override;

    bool OnKeyDown(unsigned KeyCode) override;
    bool OnKeyUp(unsigned KeyCode) override;
    bool OnLButtonDown(const POINT& Pos) override;
    bool OnLButtonUp(const POINT& Pos) override;
    bool OnLButtonDblClick(const POINT& Pos) override;

    DataField *GetDataField(void){return(mDataField);};
    DataField *SetDataField(DataField *Value);
    void SetText(const TCHAR *Value);
    void SetText(tstring&& Value);
    int SetButtonSize(int Value);

};

int dlgComboPicker(WndProperty* theProperty);

#endif
