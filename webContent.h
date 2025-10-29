#include <Arduino.h>

const char webContent[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<title>Device Config</title>
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<style>
body {
  font-family: Arial;
  margin: 10px;
  background: #f8f9fa;
  color: #333;
  width: 400px;
  margin-right: auto;
  margin-left: auto;
}
h2 {
  text-align: center;
  font-size: 1.4em;
}
form {
  background: white;
  padding: 15px;
  border-radius: 8px;
  box-shadow: 0 2px 6px rgba(0, 0, 0, 0.1);
  margin-bottom: 20px;
}
label {
  display: block;
  margin: 8px 0 4px;
  font-weight: bold;
  font-size: 0.95em;
}
input[type="number"], select {
  width: 100%;
  padding: 8px;
  border-radius: 6px;
  border: 1px solid #ccc;
  font-size: 1em;
  box-sizing: border-box;
}
fieldset {
  border: 1px solid #ddd;
  border-radius: 8px;
  margin-top: 15px;
  padding: 10px;
  background: #fff;
}
legend {
  font-weight: bold;
  font-size: 1em;
  padding: 0 8px;
}
.checkbox-group {
  display: flex;
  flex-wrap: wrap;
  gap: 4px;
  margin-bottom: 10px;
}
.checkbox-group label {
  display: flex;
  align-items: center;
  gap: 3px;
  font-weight: normal;
  background: #f1f1f1;
  padding: 5px 8px;
  border-radius: 6px;
  font-size: 0.9em;
}
button {
  width: 100%;
  background: #007bff;
  color: white;
  border: none;
  border-radius: 6px;
  padding: 10px;
  font-size: 1em;
  cursor: pointer;
  margin-top: 10px;
}
button:hover {
  background: #0056b3;
}

/* ===== Condition Groups ===== */
.group-on,
.group-off {
  padding: 8px;
  border-radius: 6px;
  margin-top: 10px;
}

.group-on {
  background: #e6f9e6;
}

.group-off {
  background: #ffecec;
}

.group-on h4,
.group-off h4 {
  margin: 0 0 6px 0;
  font-size: 1em;
}

.condition-row {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 10px;
}

.condition-row label {
  display: inline-block;
  font-weight: bold;
}

.condition-row select {
  width: auto;
  display: inline-block;
  padding: 6px;
}

/* ===== Loader Styles ===== */
#loader {
  display: none;
  position: fixed;
  top: 0;
  left: 0;
  width: 100%;
  height: 100%;
  background: rgba(255,255,255,0.7);
  z-index: 1000;
}
#loader .spinner {
  position: absolute;
  top: 50%;
  left: 50%;
  transform: translate(-50%, -50%);
  width: 60px;
  height: 60px;
  border: 6px solid #ccc;
  border-top: 6px solid #007bff;
  border-radius: 50%;
  animation: spin 1s linear infinite;
}
@keyframes spin {
  0% {transform: translate(-50%, -50%) rotate(0deg);}
  100% {transform: translate(-50%, -50%) rotate(360deg);}
}
</style>

</head>
<body>
<div id="loader"><div class="spinner"></div></div>

<h2>Device Configuration</h2>
<form id="configForm">
  <label>Reaction time (s):</label>
  <select name="reactionTime" id="reactionTime"></select><br><br>
  <div id="outputsContainer"></div>
  <button type="submit">Save</button>
</form>
<form id="rebootForm">
  <button type="submit">Reboot</button>
</form>

<script>
const INPUT_COUNT = 12, OUTPUT_COUNT = 4, logics = ['>', '>=', '<', '<=', '==', '!='];
const container = document.getElementById('outputsContainer');
const rt = document.getElementById('reactionTime');
const loader = document.getElementById('loader');

function showLoader(show) {
  loader.style.display = show ? 'block' : 'none';
}

// Populate reaction time options
for (let i = 0; i <= 120; i++) {
  rt.innerHTML += `<option value="${i}">${i}</option>`;
}

// Create output sections
for (let o = 0; o < OUTPUT_COUNT; o++) {
  const fs = document.createElement('fieldset');
  fs.innerHTML += `<legend>Output ${o + 1}</legend>`;
  const cg = document.createElement('div');
  cg.className = 'checkbox-group';
  for (let i = 0; i < INPUT_COUNT; i++) {
    cg.innerHTML += `<label><input type="checkbox" name="input${i}_out${o}">${i + 1}</label>`;
  }
  fs.appendChild(cg);

  fs.innerHTML += `
    <div class="group-on">
      <h4>ON Conditions</h4>
      <div class="condition-row">
        <label>Logic:</label>
        <select name="switchOnLogic${o}">${logics.map(l => `<option>${l}</option>`).join('')}</select>
        <label>Weight:</label>
        <select name="switchOnWeight${o}">${[...Array(13).keys()].map(i => `<option>${i}</option>`).join('')}</select>
      </div>
    </div>`;

  fs.innerHTML += `
    <div class="group-off">
      <h4>OFF Conditions</h4>
      <div class="condition-row">
        <label>Logic:</label>
        <select name="switchOffLogic${o}">${logics.map(l => `<option>${l}</option>`).join('')}</select>
        <label>Weight:</label>
        <select name="switchOffWeight${o}">${[...Array(13).keys()].map(i => `<option>${i}</option>`).join('')}</select>
      </div>
    </div>`;

  container.appendChild(fs);
}

// ===== Load Config =====
async function loadConfig() {
  showLoader(true);
  try {
    const res = await fetch('/load');
    const cfg = await res.json();
    rt.value = cfg.reactionTime;
    for (let o = 0; o < OUTPUT_COUNT; o++) {
      const out = cfg.outputs[o];
      for (let i = 0; i < INPUT_COUNT; i++) {
        const cb = document.querySelector(`[name="input${i}_out${o}"]`);
        cb.checked = (out.inputMask & (1 << i)) !== 0;
      }
      document.querySelector(`[name="switchOnLogic${o}"]`).value = out.switchOnLogic;
      document.querySelector(`[name="switchOnWeight${o}"]`).value = out.switchOnWeight;
      document.querySelector(`[name="switchOffLogic${o}"]`).value = out.switchOffLogic;
      document.querySelector(`[name="switchOffWeight${o}"]`).value = out.switchOffWeight;
    }
  } catch (err) {
    alert('Error loading config');
  } finally {
    showLoader(false);
  }
}

// ===== Save Config =====
document.getElementById('configForm').addEventListener('submit', async e => {
  e.preventDefault();
  const formData = new FormData(e.target);
  const query = new URLSearchParams(formData).toString();
  showLoader(true);
  try {
    await fetch('/save?' + query);
    alert('Saved!');
  } catch (e) {
    alert('Error saving');
  } finally {
    showLoader(false);
  }
});

// ===== Reboot =====
document.getElementById('rebootForm').addEventListener('submit', async e => {
  e.preventDefault();
  showLoader(true);
  try {
    await fetch('/reboot');
    alert('Rebooting...');
  } catch (e) {
    alert('Error');
  } finally {
    showLoader(false);
  }
});

loadConfig(); // Auto load config on page open
</script>
</body>
</html>
)rawliteral";
