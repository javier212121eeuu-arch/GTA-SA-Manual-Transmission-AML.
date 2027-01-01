# Audio source archives

Upload the 10 ZIP files supplied for this project into this folder without extracting or renaming them:

- ENGINE.zip
- EVT_SYS.zip
- FE.zip
- FXEDIT.zip
- GLOBAL.zip
- IG_GLOBAL.zip
- MIXMAPS.zip
- NISREVDATA.zip
- SHIFTING.zip
- SKIDS.zip

Then run **Actions → Extract NFS Most Wanted audio banks → Run workflow**.

The workflow reads only ABK and GIN members. It decodes supported audio banks to WAV with vgmstream and also copies the original GIN files unchanged. The resulting NFS-MW-Audio-WAV ZIP is available in the workflow Artifacts section.

Do not commit extracted WAV output or compiled tools to the mod source tree.
