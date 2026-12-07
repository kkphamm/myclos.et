const anglePicker = document.querySelector(".angle-picker");
const plates = [...document.querySelectorAll("#size-plates img")];
const angleButtons = [...anglePicker.querySelectorAll("button")];
const angleStatus = document.querySelector("#angle-status");
const defaultSources = plates.map((plate) => plate.getAttribute("src"));
let selectedAngle = "front";

function showAngle(angle) {
  plates.forEach((plate, index) => {
    const size = plate.nextElementSibling.textContent;
    plate.src = defaultSources[index].replace(/front\.webp$/, `${angle}.webp`);
    plate.alt = `${angle[0].toUpperCase()}${angle.slice(1)} view of the size ${size} tee.`;
  });
}

anglePicker.hidden = false;
anglePicker.addEventListener("click", (event) => {
  const button = event.target.closest("button[data-angle]");
  if (!button || button.dataset.angle === selectedAngle) return;

  selectedAngle = button.dataset.angle;
  showAngle(selectedAngle);
  angleButtons.forEach((option) => option.setAttribute("aria-pressed", String(option === button)));
  angleStatus.textContent = `Showing ${selectedAngle} views for all three sizes.`;
});
